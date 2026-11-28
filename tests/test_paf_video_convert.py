"""Exercise the display conversion without PAF or a physical Vita."""
import ctypes
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class VideoConversionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shutil.which("cc")
        if not compiler:
            raise unittest.SkipTest("A host C compiler is required")
        scratch = ROOT / "build/tmp"
        scratch.mkdir(exist_ok=True)
        cls.work = tempfile.TemporaryDirectory(dir=scratch)
        library = Path(cls.work.name) / "video_convert.so"
        subprocess.run([
            compiler, "-shared", "-fPIC", "-O2", "-Wall", "-Wextra", "-Werror",
            "-I" + str(ROOT / "src"), str(ROOT / "src/paf_ui/video_convert.c"),
            "-o", str(library),
        ], check=True)
        cls.library = ctypes.CDLL(str(library))
        cls.convert = cls.library.vt_paf_nv12_rgba
        cls.convert.argtypes = [
            ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32,
            ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_size_t,
        ]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_nv12_colors_visible_crop_and_row_padding(self):
        for width, height in [(1, 1), (7, 3), (8, 2), (15, 5), (17, 7), (640, 360)]:
            pitch = (width + 17) & ~1
            texture_height = (height + 17) & ~1
            stride = width * 4 + 12
            source = bytearray([203] * (pitch * texture_height * 3 // 2))
            for y in range(height):
                for x in range(width):
                    source[y * pitch + x] = (x * 47 + y * 19) % 256
            for y in range((height + 1) // 2):
                for x in range(0, width, 2):
                    offset = pitch * texture_height + y * pitch + x
                    source[offset] = (x * 11 + y * 41) % 256
                    source[offset + 1] = (x * 73 + y * 23) % 256
            input_buffer = (ctypes.c_ubyte * len(source)).from_buffer_copy(source)
            output = (ctypes.c_ubyte * (stride * height))(*([91] * (stride * height)))
            self.assertEqual(self.convert(
                input_buffer, pitch, texture_height, width, height, output, stride,
            ), 0)
            expected = bytearray([91] * (stride * height))
            for y in range(height):
                for x in range(width):
                    c = max(0, source[y * pitch + x] - 16)
                    offset = pitch * texture_height + (y // 2) * pitch + (x & ~1)
                    u = source[offset] - 128
                    v = source[offset + 1] - 128
                    rgb = [
                        (298 * c + 409 * v + 128) >> 8,
                        (298 * c - 100 * u - 208 * v + 128) >> 8,
                        (298 * c + 516 * u + 128) >> 8,
                    ]
                    start = y * stride + x * 4
                    expected[start:start + 4] = bytes(
                        [max(0, min(255, channel)) for channel in rgb] + [255]
                    )
            self.assertEqual(bytes(output), expected, (width, height))

    def test_neutral_black_and_white_have_opaque_alpha(self):
        source = (ctypes.c_ubyte * 6)(16, 235, 16, 235, 128, 128)
        output = (ctypes.c_ubyte * 16)()
        self.assertEqual(self.convert(source, 2, 2, 2, 2, output, 8), 0)
        self.assertEqual(bytes(output), bytes([0, 0, 0, 255, 255, 255, 255, 255]) * 2)

    def test_invalid_layouts_are_rejected_before_writing(self):
        source = (ctypes.c_ubyte * 256)()
        output = (ctypes.c_ubyte * 256)(*([91] * 256))
        invalid_layouts = [
            (2, 2, 3, 2, 12), (4, 2, 4, 3, 16), (4, 3, 4, 2, 16),
            (4, 2, 4, 2, 15), (4, 2, 0, 2, 16),
            (4, 2, 4, 2, 0x3F800000),  # Misread PAF scale float in the 00.09 dump.
        ]
        for pitch, texture_height, width, height, stride in invalid_layouts:
            self.assertEqual(self.convert(
                source, pitch, texture_height, width, height, output, stride,
            ), -1)
            self.assertEqual(bytes(output), bytes([91]) * 256)


if __name__ == "__main__":
    unittest.main()
