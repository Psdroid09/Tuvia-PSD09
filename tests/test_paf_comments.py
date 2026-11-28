"""Run the real WEB comment parser and continuation client with controlled replies."""
import ctypes
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Comment(ctypes.Structure):
    _fields_ = [("id", ctypes.c_char * 128), ("author", ctypes.c_char * 128),
                ("published", ctypes.c_char * 96), ("likes", ctypes.c_char * 48),
                ("replies", ctypes.c_char * 64), ("text", ctypes.c_char * 4096),
                ("reply_token", ctypes.c_char * 4096), ("avatar_url", ctypes.c_char * 512),
                ("truncated", ctypes.c_int)]


class Page(ctypes.Structure):
    _fields_ = [("items", Comment * 20), ("count", ctypes.c_int),
                ("continuation", ctypes.c_char * 4096),
                ("sort_tokens", (ctypes.c_char * 4096) * 2), ("message", ctypes.c_char * 256)]


class CommentTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc, jansson = shutil.which("cc"), ctypes.util.find_library("jansson")
        if not cc or not jansson:
            raise unittest.SkipTest("Host compiler and Jansson required")
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / "build/tmp")
        so = Path(cls.work.name) / "comments.so"
        cls.fixture = ROOT / "tests/fixtures/comments"
        subprocess.run([cc, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "external/jansson"),
            str(ROOT / "src/yt/comments.c"), str(ROOT / "src/yt/avatar.c"), str(cls.fixture / "http.c"),
            str(ROOT / "src/ui/strings_en.c"), str(ROOT / "tests/fixtures/strings_en_stub.c"),
            "-l:" + jansson, "-o", str(so)], check=True)
        cls.lib = ctypes.CDLL(str(so))
        cls.lib.yt_comments_parse.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int, ctypes.POINTER(Page)]
        cls.lib.yt_comments_get.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int,
            ctypes.POINTER(ctypes.c_int), ctypes.POINTER(Page)]
        cls.lib.comments_mock_reply.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_long]
        cls.lib.comments_mock_sent.argtypes = [ctypes.c_int]
        cls.lib.comments_mock_sent.restype = ctypes.c_char_p

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setUp(self):
        self.lib.comments_mock_reset()

    def fixture_data(self, name):
        return (self.fixture / (name + ".json")).read_bytes()

    def parse(self, data, initial=False):
        if isinstance(data, dict):
            data = json.dumps(data, ensure_ascii=False).encode()
        out = Page()
        self.assertEqual(self.lib.yt_comments_parse(data, len(data), initial, ctypes.byref(out)), 0)
        return out

    def reply(self, index, data, status=200):
        if isinstance(data, dict):
            data = json.dumps(data).encode()
        self.lib.comments_mock_reply(index, data, status)

    def fetch(self, token=b"", newest=0):
        out, cancel = Page(), ctypes.c_int(0)
        result = self.lib.yt_comments_get(b"aqz-KE-bpKQ", token, newest, ctypes.byref(cancel), ctypes.byref(out))
        return result, out

    def test_initial_token_never_uses_recommendation_continuation(self):
        out = self.parse(self.fixture_data("initial"), initial=True)
        self.assertEqual((out.count, out.continuation), (0, b"comments-first"))

    def test_modern_entity_join_preserves_thread_order_and_reply_branch(self):
        out = self.parse(self.fixture_data("modern"))
        self.assertEqual(out.count, 2)
        self.assertEqual([out.items[i].id for i in range(2)], [b"comment-A", b"comment-B"])
        self.assertEqual(out.items[0].text.decode(), "Message A / 中文 🙂")
        self.assertEqual((out.items[0].likes, out.items[0].reply_token), (b"123", b"reply-A"))
        self.assertEqual(out.items[0].avatar_url, b"https://yt3.ggpht.com/author-A=s88")
        self.assertEqual(out.continuation, b"main-next")
        self.assertEqual([s.value for s in out.sort_tokens], [b"sort-top", b"sort-new"])

    def test_classic_renderer_and_legacy_continuations(self):
        out = self.parse(self.fixture_data("classic"))
        self.assertEqual(out.count, 1)
        self.assertEqual(out.items[0].text.decode(), "Old message 中文")
        self.assertEqual((out.items[0].likes, out.items[0].replies), (b"99", b"2"))
        self.assertEqual(out.items[0].avatar_url, b"https://yt3.ggpht.com/old-author=s48")
        self.assertEqual((out.continuation, out.items[0].reply_token), (b"classic-next", b"classic-replies"))

    def test_fetch_bootstraps_then_uses_web_context_for_every_token(self):
        self.reply(0, self.fixture_data("initial"))
        self.reply(1, self.fixture_data("modern"))
        result, out = self.fetch()
        self.assertEqual((result, out.count, self.lib.comments_mock_calls()), (0, 2, 2))
        first, second = [json.loads(self.lib.comments_mock_sent(i)) for i in range(2)]
        self.assertEqual(first["videoId"], "aqz-KE-bpKQ")
        self.assertEqual(second["continuation"], "comments-first")
        self.assertTrue(all(r["context"]["client"]["clientName"] == "WEB" for r in [first, second]))

    def test_newest_uses_server_sort_token_and_replies_use_exact_token(self):
        self.reply(0, self.fixture_data("initial"))
        self.reply(1, self.fixture_data("modern"))
        self.reply(2, self.fixture_data("classic"))
        self.assertEqual(self.fetch(newest=1)[0], 0)
        self.assertEqual(json.loads(self.lib.comments_mock_sent(2))["continuation"], "sort-new")
        self.lib.comments_mock_reset()
        self.reply(0, self.fixture_data("classic"))
        self.assertEqual(self.fetch(token=b"reply-A")[0], 0)
        self.assertEqual(json.loads(self.lib.comments_mock_sent(0))["continuation"], "reply-A")
        self.assertEqual(self.lib.comments_mock_calls(), 1)

    def test_disabled_empty_error_and_cancel_are_distinct(self):
        self.reply(0, {"messageRenderer": {"text": {"simpleText": "Comments disabled"}}})
        result, out = self.fetch()
        self.assertEqual((result, out.count, out.message), (0, 0, b"Comments disabled"))
        self.lib.comments_mock_reset()
        self.reply(0, {}, status=503)
        self.assertLess(self.fetch()[0], 0)
        self.lib.comments_mock_reset()
        self.reply(0, self.fixture_data("initial"))
        self.lib.comments_mock_cancel(1)
        self.assertLess(self.fetch()[0], 0)
        self.assertEqual(self.lib.comments_mock_calls(), 1)

    def test_unicode_limits_deduplication_and_page_bound(self):
        renderer = {"commentId": "same", "authorText": {"simpleText": "😀" * 100},
                    "contentText": {"runs": [{"text": "中😀" * 2000}]}}
        out = self.parse({"items": [{"commentRenderer": renderer}] * 30})
        self.assertEqual(out.count, 1)
        out.items[0].author.decode("utf-8")
        out.items[0].text.decode("utf-8")
        self.assertEqual(out.items[0].truncated, 1)
        rows = [{"commentRenderer": {"commentId": str(i), "contentText": {"simpleText": "ok"}}} for i in range(40)]
        self.assertEqual(self.parse({"items": rows}).count, 20)

    def test_live_web_schema_when_captured(self):
        raw = ROOT / "build/tmp/comments-live-page.json"
        if not raw.exists():
            self.skipTest("No optional anonymous WEB response captured")
        out = self.parse(raw.read_bytes())
        self.assertGreater(out.count, 0)
        self.assertTrue(out.items[0].reply_token)
        self.assertTrue(out.continuation)
        for name in ["newest", "replies"]:
            raw = ROOT / ("build/tmp/comments-live-" + name + ".json")
            if raw.exists():
                self.assertGreater(self.parse(raw.read_bytes()).count, 0)
