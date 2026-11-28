"""Run the real handoff client with controlled HTTP replies and a server QR PNG."""
import base64
import ctypes
import ctypes.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Auth(ctypes.Structure):
    _fields_ = [("device_code", ctypes.c_char * 256), ("user_code", ctypes.c_char * 32),
                ("verification_url", ctypes.c_char * 128),
                ("interval_seconds", ctypes.c_int), ("expires_in_seconds", ctypes.c_int)]


class LoginQrTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("cc")
        mbed = ctypes.util.find_library("mbedcrypto")
        jansson = ctypes.util.find_library("jansson")
        if not compiler or not mbed or not jansson:
            raise unittest.SkipTest("A host compiler, mbedcrypto and Jansson are required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(parents=True, exist_ok=True)
        cls.work = tempfile.TemporaryDirectory(dir=scratch)
        library = Path(cls.work.name) / "login-qr.so"
        subprocess.run([compiler, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "external/jansson"),
            "-idirafter", str(ROOT / "build/host-tools/vitasdk/arm-vita-eabi/include"),
            str(ROOT / "src/yt/login_qr.c"),
            str(ROOT / "tests/fixtures/paf_settings/login_qr_http.c"),
            "-l:" + mbed, "-l:" + jansson, "-o", str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.yt_login_qr.argtypes = [ctypes.POINTER(Auth), ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_size_t)]
        cls.lib.qr_mock_reply.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_long,
                                         ctypes.c_int, ctypes.c_int]
        cls.lib.qr_mock_image.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        cls.lib.qr_mock_sent.restype = ctypes.c_char_p
        cls.lib.qr_mock_free.argtypes = [ctypes.c_void_p]
        cls.png = (ROOT / "tests/fixtures/login-qr-test-code.png").read_bytes()

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def fetch(self, url=None, raw=None, status=200, transport=0, cancel_after=0):
        if raw is None:
            if url is None:
                url = "data:image/png;base64," + base64.b64encode(self.png).decode()
            raw = json.dumps({"rapidQrRenderer": {"qrCodeRenderer": {"qrCodeImage": {
                "thumbnails": [{"url": url}]}}}}).encode()
        self.lib.qr_mock_reply(raw, len(raw), status, transport, cancel_after)
        auth = Auth(device_code=b"do-not-transmit-the-device-code", user_code=b'TEST-"CODE')
        cancel = ctypes.c_int(0)
        out, length = ctypes.c_void_p(), ctypes.c_size_t()
        result = self.lib.yt_login_qr(ctypes.byref(auth), ctypes.byref(cancel),
                                     ctypes.byref(out), ctypes.byref(length))
        data = ctypes.string_at(out, length.value) if out.value else None
        if out.value:
            self.lib.qr_mock_free(out)
        return result, data, length.value

    def test_actual_server_png_and_request_uses_only_current_user_code(self):
        result, image, size = self.fetch()
        self.assertEqual((result, image, size), (0, self.png, len(self.png)))
        sent = json.loads(self.lib.qr_mock_sent())
        self.assertEqual(sent["handoffQrParams"]["rapidQrParams"]["userCode"], 'TEST-"CODE')
        self.assertEqual(sent["context"]["client"]["hl"], "zh-TW")
        self.assertNotIn(b"do-not-transmit-the-device-code", self.lib.qr_mock_sent())

    def test_https_image_reply(self):
        self.lib.qr_mock_image(self.png, len(self.png))
        self.assertEqual(self.fetch(url="https://i.ytimg.com/qr-test.png")[1], self.png)
        self.assertEqual(self.lib.qr_mock_get_calls(), 1)

    def test_missing_invalid_or_insecure_image_keeps_output_empty(self):
        for kwargs in [{"raw": b"not json"}, {"raw": b"{}"},
                       {"url": "data:image/png;base64,@@@@"},
                       {"url": "data:image/png;base64,SGVsbG8="},
                       {"url": "http://i.ytimg.com/qr-test.png"}]:
            self.assertEqual(self.fetch(**kwargs), (-1, None, 0))

    def test_unreasonable_png_dimensions_are_rejected_before_native_decode(self):
        image = bytearray(self.png)
        image[16:24] = (100000).to_bytes(4, "big") * 2
        url = "data:image/png;base64," + base64.b64encode(image).decode()
        self.assertEqual(self.fetch(url=url), (-1, None, 0))

    def test_http_failure_and_cancellation_leave_manual_sign_in_usable(self):
        for kwargs in [{"status": 500}, {"transport": -1}, {"cancel_after": 1}]:
            self.assertEqual(self.fetch(**kwargs), (-1, None, 0))
