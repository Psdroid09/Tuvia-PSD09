"""Avatar schemas, image bounds, anonymous lookup and recycled native cells."""
import ctypes
import ctypes.util
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AvatarTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc, cxx, jansson = shutil.which("cc"), shutil.which("c++"), ctypes.util.find_library("jansson")
        if not cc or not cxx or not jansson:
            raise unittest.SkipTest("Host compilers and Jansson required")
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / "build/tmp")
        cls.temp = Path(cls.work.name)
        fixture = ROOT / "tests/fixtures/avatars"
        shared = cls.temp / "avatars.so"
        includes = ["-I" + str(ROOT / "src"), "-I" + str(ROOT / "external/jansson")]
        subprocess.run([cc, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", *includes,
            str(ROOT / "src/yt/avatar.c"), str(ROOT / "src/yt/avatar_lookup.c"),
            str(ROOT / "src/yt/parse.c"), str(fixture / "http.c"), "-l:" + jansson, "-o", str(shared)], check=True)
        cls.lib = ctypes.CDLL(str(shared))
        cls.lib.json_loads.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p]
        cls.lib.json_loads.restype = ctypes.c_void_p
        cls.lib.json_delete.argtypes = [ctypes.c_void_p]
        cls.lib.yt_avatar_url.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p]
        for name in ["yt_avatar_pick", "yt_avatar_video", "yt_avatar_owner"]:
            getattr(cls.lib, name).argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
        cls.lib.yt_avatar_lookup.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int), ctypes.c_void_p, ctypes.c_size_t]
        cls.lib.yt_avatar_image_valid.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
        cls.lib.avatar_mock.argtypes = [ctypes.c_char_p]
        obj = cls.temp / "avatar.o"
        subprocess.run([cc, "-Wall", "-Wextra", "-Werror", *includes,
            "-c", str(ROOT / "src/yt/avatar.c"), "-o", str(obj)], check=True)
        cls.harness = cls.temp / "avatar-cache-test"
        subprocess.run([cxx, "-std=c++11", "-Wall", "-Wextra", "-Werror", "-I" + str(fixture), *includes,
            str(ROOT / "src/paf_ui/avatars.cpp"), str(fixture / "harness.cpp"), str(obj),
            "-l:" + jansson, "-o", str(cls.harness)], check=True)
        cls.parser = cls.temp / "parser-test"
        subprocess.run([cc, *includes, str(ROOT / "tests/test_parse.c"),
            str(ROOT / "src/yt/parse.c"), str(ROOT / "src/yt/avatar.c"),
            "-l:" + jansson, "-o", str(cls.parser)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def extract(self, name, value):
        if not isinstance(value, bytes):
            value = json.dumps(value).encode()
        node = self.lib.json_loads(value, 0, None)
        self.assertTrue(node)
        out = ctypes.create_string_buffer(512)
        getattr(self.lib, name)(out, len(out), node)
        self.lib.json_delete(node)
        return out.value

    def test_avatar_size_selection_and_protocol_relative_url(self):
        out = self.extract("yt_avatar_pick", {"thumbnails": [
            {"url": "https://yt3.ggpht.com/large", "width": 512},
            {"url": "//yt3.googleusercontent.com/profile=s88", "width": 88}]})
        self.assertEqual(out, b"https://yt3.googleusercontent.com/profile=s88")

    def test_unsafe_or_truncated_avatar_urls_are_not_requested(self):
        out = ctypes.create_string_buffer(512)
        for url in [b"http://yt3.ggpht.com/a", b"https://yt3.ggpht.com.evil.test/a",
                    b"https://localhost/a", b"https://user@yt3.ggpht.com/a",
                    b"https://yt3.ggpht.com/a\r\nHeader: value", b"https://yt3.ggpht.com/" + b"a" * 512]:
            self.assertEqual(self.lib.yt_avatar_url(out, len(out), url), 0)
            self.assertEqual(out.value, b"")

    def test_feed_avatar_never_uses_video_thumbnail(self):
        thumb = {"thumbnails": [{"url": "https://i.ytimg.com/vi/aqz-KE-bpKQ/default.jpg", "width": 320}]}
        self.assertEqual(self.extract("yt_avatar_video", {"thumbnail": thumb}), b"")
        self.assertEqual(self.extract("yt_avatar_video", {"channelThumbnail": {
            "thumbnails": [{"url": "https://yt3.ggpht.com/channel", "width": 88}]}, "thumbnail": thumb}),
            b"https://yt3.ggpht.com/channel")

    def test_view_model_avatar_and_owner_exclude_recommendations(self):
        avatar = {"avatarViewModel": {"image": {"sources": [{"url": "https://yt3.ggpht.com/owner", "width": 88}]}}}
        self.assertEqual(self.extract("yt_avatar_video", {"decoratedAvatarViewModel": {"avatar": avatar}}), b"https://yt3.ggpht.com/owner")
        tree = {"contents": {"secondaryResults": {"videoOwnerRenderer": {"thumbnail": {
            "thumbnails": [{"url": "https://yt3.ggpht.com/wrong", "width": 88}]}}}}}
        self.assertEqual(self.extract("yt_avatar_owner", tree), b"")

    def test_lookup_uses_anonymous_web_request(self):
        self.lib.avatar_mock(b'{"contents":{"videoOwnerRenderer":{"thumbnail":{"thumbnails":[{"url":"https://yt3.ggpht.com/owner","width":88}]}}}}')
        out, cancel = ctypes.create_string_buffer(512), ctypes.c_int(0)
        self.assertEqual(self.lib.yt_avatar_lookup(b"aqz-KE-bpKQ", ctypes.byref(cancel), out, len(out)), 0)
        self.assertEqual((out.value, self.lib.avatar_calls()), (b"https://yt3.ggpht.com/owner", 1))

    def test_image_dimensions_and_invalid_formats_are_checked_before_paf(self):
        png = b"\x89PNG\r\n\x1a\n" + struct.pack(">I", 13) + b"IHDR" + struct.pack(">II", 88, 88) + b"\0" * 9
        jpeg = b"\xff\xd8\xff\xc0\0\x0b\x08\0\x58\0\x58\x01\x01\x11\0"
        self.assertEqual(self.lib.yt_avatar_image_valid(png, len(png)), 1)
        self.assertEqual(self.lib.yt_avatar_image_valid(jpeg, len(jpeg)), 1)
        huge = png[:16] + struct.pack(">II", 20000, 20000) + png[24:]
        for image in [huge, b"RIFFwebp-not-a-jpeg", b"\xff\xd8\xff\xe0\xff\xff", b"<svg/>"]:
            self.assertEqual(self.lib.yt_avatar_image_valid(image, len(image)), 0)

    def test_recycled_cell_and_canonical_avatar_cache(self):
        subprocess.run([str(self.harness), "lifecycle"], check=True, timeout=10)

    def test_deduplication_scopes_eviction_and_decode_failure(self):
        subprocess.run([str(self.harness), "cache"], check=True, timeout=10)

    def test_round_avatar_has_transparent_corners_and_preserves_original_cache(self):
        subprocess.run([str(self.harness), "round"], check=True, timeout=10)

    def test_selected_owner_avatar_is_prioritized_over_prefetched_neighbours(self):
        subprocess.run([str(self.harness), "priority"], check=True, timeout=10)

    def test_channel_avatar_refresh_keeps_the_last_successful_image(self):
        subprocess.run([str(self.harness), "refresh"], check=True, timeout=10)

    def test_image_worker_lists_url_avatars_and_backend_keeps_lookups(self):
        subprocess.run([str(self.harness), "worker"], check=True, timeout=10)

    def test_existing_parser_fixtures_still_pass(self):
        subprocess.run([str(self.parser)], cwd=ROOT / "tests", check=True, timeout=15, stdout=subprocess.DEVNULL)

    def test_current_home_and_owner_schema_when_captured(self):
        home = json.loads((ROOT / "tests/fixtures/browse_home_visionos.json").read_bytes())
        def renderer(v):
            if isinstance(v, dict):
                if "compactVideoRenderer" in v:
                    return v["compactVideoRenderer"]
                for child in v.values():
                    hit = renderer(child)
                    if hit:
                        return hit
            elif isinstance(v, list):
                for child in v:
                    hit = renderer(child)
                    if hit:
                        return hit
        self.assertTrue(self.extract("yt_avatar_video", renderer(home)))
        live = ROOT / "build/tmp/comments-live-next.json"
        if live.exists():
            self.assertTrue(self.extract("yt_avatar_owner", live.read_bytes()))
