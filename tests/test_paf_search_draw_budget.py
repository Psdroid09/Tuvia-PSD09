"""Regress the search crash's overdraw and retained Home-pane visibility."""
import ctypes as C
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


def frontend_source():
    """probe.cpp and the pages split out of it, as one text."""
    return '\n'.join(path.read_text(encoding='utf8') for path in sorted((ROOT / 'src/paf_ui').glob('*.cpp')))


class SearchDrawBudgetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc')
        if not cc:
            raise unittest.SkipTest('A host C compiler is required')
        cls.work = tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp')
        library = Path(cls.work.name) / 'header-gradient.so'
        subprocess.run([cc, '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(ROOT / 'src'), str(ROOT / 'src/paf_ui/header_gradient.c'),
                        '-o', str(library)], check=True)
        cls.lib = C.CDLL(str(library))
        cls.fill = cls.lib.vt_header_gradient_fill
        cls.fill.argtypes = [C.POINTER(C.c_ubyte), C.c_size_t, C.c_size_t, C.c_size_t]

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def test_gradient_matches_native_gray_and_each_row_opacity_with_padding(self):
        width, stride = 8, 48
        for height in [70, 72, 84]:
            with self.subTest(height=height):
                buffer = (C.c_ubyte * (height * stride))(*([0xA5] * (height * stride)))
                self.assertEqual(self.fill(buffer, width, height, stride), 1)
                for row in range(height):
                    expected_alpha = int((1 - (row + .5) / height) * 255 + .5)
                    for column in range(width):
                        start = row * stride + column * 4
                        self.assertEqual(list(buffer[start:start + 4]), [239, 239, 239, expected_alpha])
                    self.assertEqual(list(buffer[row * stride + width * 4:(row + 1) * stride]), [0xA5] * 16)

    def test_invalid_layouts_leave_the_output_untouched(self):
        buffer = (C.c_ubyte * 64)(*([0xA5] * 64))
        for width, height, stride in [(0, 1, 32), (8, 0, 32), (8, 2, 31), (8, 2, 0),
                                      (C.c_size_t(-1).value, 1, 32), (8, C.c_size_t(-1).value, 32)]:
            self.assertEqual(self.fill(buffer, width, height, stride), 0)
            self.assertEqual(list(buffer), [0xA5] * 64)
        self.assertEqual(self.fill(None, 8, 2, 32), 0)

    def test_shared_header_gradient_uses_one_native_draw_plane(self):
        root = ET.parse(ROOT / 'resource/vitube.xml')
        gradient = root.find(".//plane[@id='home_header_gradient']")
        self.assertIsNotNone(gradient)
        self.assertEqual(gradient.get('style'), 'plain_icon')
        self.assertEqual(len(list(gradient.iter('plane'))), 1)
        self.assertEqual(gradient.find('layout_hint').get('size'), '856, 84')

    def test_settling_the_pager_keeps_covered_home_content_hidden(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('A host C++ compiler is required')
        source = frontend_source()
        function = re.search(r'void finish_home_settle\(\) \{.*?\n\}', source, re.S)
        self.assertIsNotNone(function)
        fixture = (ROOT / 'tests/fixtures/paf_settings/home_visibility_harness.cpp').read_text(encoding='utf8')
        directory = Path(self.work.name)
        harness = directory / 'home-visibility.cpp'
        harness.write_text(fixture.replace('// FUNCTION_UNDER_TEST', function.group()), encoding='utf8')
        executable = directory / 'home-visibility'
        subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                        str(harness), '-o', str(executable)], check=True)
        subprocess.run([str(executable)], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
