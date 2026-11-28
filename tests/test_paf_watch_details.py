"""Public watch metadata preserves counts, dates, subscriber labels and description text."""
import ctypes
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Details(ctypes.Structure):
    _fields_ = [("views", ctypes.c_char * 128), ("published", ctypes.c_char * 96),
                ("subscribers", ctypes.c_char * 96), ("channel_id", ctypes.c_char * 25),
                ("channel", ctypes.c_char * 80),
                ("avatar_url", ctypes.c_char * 512), ("description", ctypes.c_char * 8192),
                ("truncated", ctypes.c_int), ("title", ctypes.c_char * 512), ("comments", ctypes.c_char * 64)]


class WatchDetailsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc, jansson = shutil.which("cc"), ctypes.util.find_library("jansson")
        if not cc or not jansson:
            raise unittest.SkipTest("Host compiler and Jansson required")
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / "build/tmp")
        so = Path(cls.work.name) / "watch-details.so"
        subprocess.run([cc, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "external/jansson"),
            str(ROOT / "src/yt/watch_details.c"), str(ROOT / "src/yt/avatar.c"),
            str(ROOT / "tests/fixtures/avatars/http.c"), "-l:" + jansson, "-o", str(so)], check=True)
        cls.lib = ctypes.CDLL(str(so))
        cls.lib.yt_watch_details_parse.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(Details)]
        cls.lib.yt_watch_details_get.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(Details)]
        cls.lib.avatar_mock.argtypes = [ctypes.c_char_p]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def raw(self, description=None):
        return {"contents": {"twoColumnWatchNextResults": {"results": {"results": {"contents": [
            {"videoPrimaryInfoRenderer": {"viewCount": {"videoViewCountRenderer": {
                "viewCount": {"simpleText": "469,020 views"}}}, "dateText": {"simpleText": "Oct 30, 2026"}}},
            {"videoSecondaryInfoRenderer": {"owner": {"videoOwnerRenderer": {
                "title": {"runs": [{"text": "影片作者"}]},
                "subscriberCountText": {"simpleText": "123K subscribers"},
                "navigationEndpoint": {"browseEndpoint": {"browseId": "UC" + "A" * 22}},
                "thumbnail": {"thumbnails": [{"url": "https://yt3.ggpht.com/creator=s88", "width": 88}]}}},
                "attributedDescription": {"content": description if description is not None else "還有獎勵 大期待啦~\n\nSecond paragraph."}}}
        ]}}}}}

    def parse(self, value):
        raw = value if isinstance(value, bytes) else json.dumps(value, ensure_ascii=False).encode()
        out = Details()
        self.assertEqual(self.lib.yt_watch_details_parse(raw, len(raw), ctypes.byref(out)), 0)
        return out

    def test_view_count_date_subscribers_and_owner_stay_distinct(self):
        out = self.parse(self.raw())
        self.assertEqual((out.views, out.published, out.subscribers),
            (b"469,020 views", b"Oct 30, 2026", b"123K subscribers"))
        self.assertEqual(out.channel_id, b"UC" + b"A" * 22)
        self.assertEqual(out.channel.decode(), "影片作者")
        self.assertEqual(out.avatar_url, b"https://yt3.ggpht.com/creator=s88")

    def test_full_unicode_title_and_available_comment_count_are_metadata(self):
        value=self.raw();items=value["contents"]["twoColumnWatchNextResults"]["results"]["results"]["contents"]
        title="這是超過舊版標題長度的完整短片標題🙂"*6
        items[0]['videoPrimaryInfoRenderer']['title']={'runs':[{'text':title}]}
        items.append({'commentsEntryPointHeaderRenderer':{'commentCount':{'simpleText':'1.2K'}}})
        out=self.parse(value);self.assertEqual(out.title.decode(),title);self.assertEqual(out.comments,b'1.2K')

    def test_missing_comment_count_stays_empty_and_long_title_preserves_utf8(self):
        value=self.raw();items=value["contents"]["twoColumnWatchNextResults"]["results"]["results"]["contents"]
        items[0]['videoPrimaryInfoRenderer']['title']={'simpleText':'中🙂'*300}
        out=self.parse(value);out.title.decode();self.assertLess(len(out.title),512);self.assertEqual(out.comments,b'')

    def test_current_shorts_information_is_available_without_opening_a_player(self):
        path=ROOT/'build/shorts-live-next.json'
        if not path.exists():self.skipTest('Optional Shorts next capture unavailable')
        out=self.parse(path.read_bytes());self.assertTrue(out.title);self.assertTrue(out.channel_id.startswith(b'UC'))

    def test_description_preserves_paragraphs_unicode_and_more_than_512_characters(self):
        body = "段落與 emoji 🙂\n\n" + "Long description. " * 100
        out = self.parse(self.raw(body))
        self.assertEqual(out.description.decode(), body)
        self.assertEqual(out.truncated, 0)

    def test_legacy_description_runs_and_missing_subscriber_counts(self):
        value = self.raw()
        secondary = value["contents"]["twoColumnWatchNextResults"]["results"]["results"]["contents"][1]["videoSecondaryInfoRenderer"]
        del secondary["attributedDescription"]
        secondary["description"] = {"runs": [{"text": "first\n"}, {"text": "第二段"}]}
        del secondary["owner"]["videoOwnerRenderer"]["subscriberCountText"]
        out = self.parse(value)
        self.assertEqual(out.description.decode(), "first\n第二段")
        self.assertEqual(out.subscribers, b"")

    def test_recommendation_owner_is_not_the_current_video_owner(self):
        value = self.raw()
        primary = value["contents"]["twoColumnWatchNextResults"]["results"]["results"]["contents"][0]
        tree = {"contents": {"twoColumnWatchNextResults": {
            "secondaryResults": self.raw(), "results": primary}}}
        out = self.parse(tree)
        self.assertEqual(out.views, b"469,020 views")
        self.assertEqual((out.subscribers, out.description, out.avatar_url), (b"", b"", b""))

    def test_description_byte_limit_preserves_utf8(self):
        out = self.parse(self.raw("中🙂" * 3000))
        out.description.decode("utf-8")
        self.assertLess(len(out.description), 8192)
        self.assertEqual(out.truncated, 1)

    def test_empty_and_error_responses_do_not_become_fake_counts(self):
        for raw in [b"{}", b'{"error":{"code":403}}', b"not json"]:
            out = Details()
            self.assertLess(self.lib.yt_watch_details_parse(raw, len(raw), ctypes.byref(out)), 0)
            self.assertEqual(out.subscribers, b"")

    def test_network_read_is_anonymous_and_cancellable(self):
        self.lib.avatar_mock(json.dumps(self.raw()).encode())
        cancel, out = ctypes.c_int(0), Details()
        self.assertEqual(self.lib.yt_watch_details_get(b"aqz-KE-bpKQ", ctypes.byref(cancel), ctypes.byref(out)), 0)
        self.assertEqual(out.subscribers, b"123K subscribers")
        cancel.value = 1
        self.assertLess(self.lib.yt_watch_details_get(b"aqz-KE-bpKQ", ctypes.byref(cancel), ctypes.byref(out)), 0)

    def test_current_public_web_schema_when_captured(self):
        path = ROOT / "build/tmp/comments-live-next.json"
        if not path.exists():
            self.skipTest("Optional public WEB capture unavailable")
        out = self.parse(path.read_bytes())
        self.assertTrue(out.views)
        self.assertTrue(out.published)
        self.assertTrue(out.subscribers)
        self.assertTrue(out.channel)
        self.assertTrue(out.description)
