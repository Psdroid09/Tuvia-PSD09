"""Verify geometry consumes measured text instead of reserving empty lines."""
import ctypes as C
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Layout(C.Structure):
    _fields_ = [(name, C.c_float) for name in
                ['body_height', 'open_height', 'replies_top', 'row_height']]


class CommentLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc')
        if not cc:
            raise unittest.SkipTest('Host compiler required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        library = Path(cls.work.name) / 'comment-layout.so'
        subprocess.run([cc, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
            '-I' + str(ROOT / 'src'), str(ROOT / 'src/paf_ui/comment_layout.c'),
            '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.lib.vt_comment_layout.argtypes = [C.c_uint, C.c_int, C.c_int, C.POINTER(Layout)]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def layout(self, lines, text=True, replies=False):
        out = Layout()
        self.lib.vt_comment_layout(lines, text, replies, C.byref(out))
        return out

    def test_one_two_and_three_lines_have_equal_bottom_spacing(self):
        rows = [self.layout(n) for n in [1, 2, 3]]
        self.assertEqual([r.row_height for r in rows], [94, 118, 142])
        for r in rows:
            self.assertEqual(r.row_height - (54 + r.body_height), 12)

    def test_long_comments_keep_growing_past_the_old_preview_height(self):
        for n in [4, 20, 512, 4096]:
            r = self.layout(n)
            self.assertGreaterEqual(r.body_height, n * 24)
            self.assertEqual(r.row_height - self.layout(n - 1).row_height, 24)

    def test_replies_follow_the_text_without_reserving_space_when_absent(self):
        for n in [1, 2, 3, 25]:
            r = self.layout(n, replies=True)
            self.assertEqual(r.replies_top, 54 + r.body_height + 4)
            self.assertEqual(r.row_height, self.layout(n).row_height + 32)
            self.assertEqual(r.row_height - r.replies_top - 32, 8)

    def test_pending_measurement_does_not_collapse_nonempty_text(self):
        r = self.layout(0)
        self.assertEqual(r.row_height, self.layout(1).row_height)
        self.assertGreaterEqual(r.body_height, 24)

    def test_empty_comment_has_no_blank_body_lines(self):
        for n in [0, 1, 3]:
            r = self.layout(n, text=False)
            self.assertEqual((r.body_height, r.row_height), (0, 66))

    def test_measurement_is_bounded_without_unsigned_overflow(self):
        self.assertEqual(self.layout(2**32 - 1).row_height,
                         self.layout(4096).row_height)
