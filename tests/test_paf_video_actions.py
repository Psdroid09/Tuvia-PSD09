"""Exercise actual rating requests, read-only RYD counts, and the local share QR."""
import ctypes
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Actions(ctypes.Structure):
    _fields_ = [("rating", ctypes.c_int), ("known", ctypes.c_int),
                ("likes", ctypes.c_char * 64), ("dislikes", ctypes.c_char * 64)]


class VideoActionsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc, jansson = shutil.which("cc"), ctypes.util.find_library("jansson")
        if not cc or not jansson:
            raise unittest.SkipTest("host compiler and Jansson required")
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / "build/tmp")
        so = Path(cls.work.name) / "actions.so"
        subprocess.run([cc, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-Dtime=action_mock_time",
            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "external/jansson"),
            "-I" + str(ROOT / "external/qrcodegen"),
            str(ROOT / "src/yt/video_actions.c"), str(ROOT / "src/yt/share_qr.c"),
            str(ROOT / "external/qrcodegen/qrcodegen.c"),
            str(ROOT / "tests/fixtures/video_actions_http.c"), str(ROOT / "src/ui/strings_en.c"),
            str(ROOT / "tests/fixtures/strings_en_stub.c"), "-l:" + jansson,
            "-o", str(so)], check=True)
        cls.lib = ctypes.CDLL(str(so))
        cls.lib.action_mock.argtypes = [ctypes.c_char_p] * 3 + [ctypes.c_int] + [ctypes.c_long] * 3
        cls.lib.action_mock_error_body.argtypes = [ctypes.c_char_p]
        cls.lib.yt_video_actions_get.argtypes = [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(Actions)]
        cls.lib.yt_video_rate.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(ctypes.c_int)]
        cls.lib.action_mock_sent.restype = cls.lib.action_mock_endpoint.restype = ctypes.c_char_p
        cls.lib.yt_share_qr.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t]
        cls.counter = 0

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setup(self, next=None, rating="none", counts=None, login=True, rate_status=200, fallback_status=204, counts_status=200):
        type(self).counter += 1
        self.id = ("T%010d" % self.counter).encode()
        r = {"items": [{"videoId": self.id.decode(), "rating": rating}]}
        self.lib.action_mock(json.dumps(next or {}).encode(), json.dumps(r).encode(),
            json.dumps(counts or {}).encode(), login, rate_status, fallback_status, counts_status)
        self.cancel = ctypes.c_int(0)

    def get(self):
        out = Actions()
        self.assertEqual(self.lib.yt_video_actions_get(self.id, ctypes.byref(self.cancel), ctypes.byref(out)), 0)
        return out

    def test_like_dislike_and_remove_use_authenticated_tv_target(self):
        for rating, endpoint in [(1, "like/like"), (2, "like/dislike"), (0, "like/removelike")]:
            self.setup()
            self.assertEqual(self.lib.yt_video_rate(self.id, rating, ctypes.byref(self.cancel)), 0)
            body = json.loads(self.lib.action_mock_sent())
            self.assertEqual(body["target"], {"videoId": self.id.decode()})
            self.assertEqual(body["context"]["client"]["clientName"], "TVHTML5")
            self.assertIn(endpoint.encode(), self.lib.action_mock_endpoint())
            self.assertEqual(self.lib.action_mock_fallback(), 0)

    def test_rejected_innertube_uses_data_api_and_reports_failed_write(self):
        self.setup(rate_status=403)
        self.assertEqual(self.lib.yt_video_rate(self.id, 1, ctypes.byref(self.cancel)), 0)
        self.assertEqual(self.lib.action_mock_fallback(), 1)
        self.setup(rate_status=403, fallback_status=403)
        self.assertLess(self.lib.yt_video_rate(self.id, 2, ctypes.byref(self.cancel)), 0)

    def test_error_json_is_not_a_success_and_logged_out_never_writes(self):
        self.setup(fallback_status=403)
        self.lib.action_mock_error_body(b'{"error":{"code":403}}')
        self.assertLess(self.lib.yt_video_rate(self.id, 1, ctypes.byref(self.cancel)), 0)
        self.setup(login=False)
        self.assertLess(self.lib.yt_video_rate(self.id, 1, ctypes.byref(self.cancel)), 0)
        self.assertEqual(self.lib.action_mock_posts(), 0)

    def test_get_rating_overrides_button_commands_and_ryd_has_no_auth(self):
        self.setup(next={"likeButtonRenderer": {"likeStatus": "LIKE"}}, rating="dislike",
                   counts={"likes": 12345, "dislikes": 987})
        out = self.get()
        self.assertEqual((out.rating, out.known), (2, 1))
        self.assertEqual((out.likes, out.dislikes), (b"12.3K", b"987"))
        self.get()
        self.assertEqual(self.lib.action_mock_ryd(), 1)

    def test_anonymous_command_is_not_selected_and_missing_counts_stay_empty(self):
        self.setup(next={"toggleButtonRenderer": {"isToggled": False,
            "defaultServiceEndpoint": {"likeEndpoint": {"status": "LIKE"}}}}, login=False)
        out = self.get()
        self.assertEqual((out.rating, out.known, out.dislikes), (0, 0, b""))

    def test_ryd_rate_limit_backs_off_without_affecting_account_rating(self):
        self.setup(counts_status=429, rating="like")
        out = self.get()
        self.assertEqual((out.rating, out.known, out.dislikes), (1, 1, b""))
        self.id = b"Retry000001"
        self.get()
        self.assertEqual(self.lib.action_mock_ryd(), 1)

    def test_invalid_negative_or_wrong_video_counts_are_not_shown(self):
        for counts in [{"likes": 1, "dislikes": -2},
                       {"id": "AnotherID01", "likes": 2, "dislikes": 3}]:
            self.setup(counts=counts)
            out = self.get()
            self.assertEqual((out.likes, out.dislikes), (b"", b""))

    def test_id_validation_blocks_path_or_query_injection(self):
        self.setup()
        for bad in [b"../bad/path", b"a?&12345678", b"short", b"a" * 12]:
            self.assertLess(self.lib.yt_video_rate(bad, 1, ctypes.byref(self.cancel)), 0)
        self.assertEqual(self.lib.action_mock_posts(), 0)

    def test_cancelled_write_does_not_send_a_fallback_mutation(self):
        self.setup(rate_status=403)
        self.lib.action_mock_cancel(1)
        self.assertLess(self.lib.yt_video_rate(self.id, 1, ctypes.byref(self.cancel)), 0)
        self.assertEqual(self.lib.action_mock_fallback(), 0)

    def test_share_raster_stride_quiet_zone_and_only_opaque_black_white(self):
        width, stride = 270, 1104
        raster = (ctypes.c_ubyte * (stride * width))(*([0xBA] * (stride * width)))
        self.assertEqual(self.lib.yt_share_qr(b"dQw4w9WgXcQ", raster, width, stride), 0)
        raw = bytes(raster)
        for y in range(width):
            self.assertEqual(raw[y * stride + width * 4:(y + 1) * stride], bytes([0xBA] * 24))
            self.assertEqual(raw[y * stride:y * stride + 16 * 4], b"\xff" * 64)
        self.assertEqual({raw[y * stride + x * 4:y * stride + x * 4 + 4]
            for y in range(width) for x in range(width)}, {b"\x00\x00\x00\xff", b"\xff" * 4})
        self.assertLess(self.lib.yt_share_qr(b"../bad/path", raster, width, stride), 0)

    def test_share_qr_decodes_to_current_public_video_url(self):
        decoder = ROOT / "build/host-tools/qr-validation"
        if not decoder.exists():
            self.skipTest("Optional independent ZXing decoder is not installed")
        sys.path.insert(0, str(decoder))
        import zxingcpp
        from PIL import Image
        for video_id in [b"dQw4w9WgXcQ", b"_-azAZ01987"]:
            raster = (ctypes.c_ubyte * (270 * 270 * 4))()
            self.assertEqual(self.lib.yt_share_qr(video_id, raster, 270, 1080), 0)
            image = Image.frombytes("RGBA", (270, 270), bytes(raster)).convert("RGB")
            decoded = zxingcpp.read_barcode(image)
            self.assertIsNotNone(decoded)
            self.assertEqual(decoded.text, "https://youtu.be/" + video_id.decode())
