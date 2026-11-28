"""Exercise real cursor parsing, client routing, and bounded feed appends."""
import ctypes.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class PaginationTests(unittest.TestCase):
    def test_cursors_and_scrollback(self):
        cc, jansson = shutil.which('cc'), ctypes.util.find_library('jansson')
        if not cc or not jansson:
            self.skipTest('Host compiler and Jansson required')
        with tempfile.TemporaryDirectory(dir=ROOT / 'build/tmp') as tmp:
            exe = Path(tmp) / 'pagination-api'
            sources = ['tests/fixtures/pagination_api.c', 'src/paf_ui/pagination.c',
                       'src/yt/innertube.c', 'src/yt/parse.c', 'src/yt/avatar.c']
            subprocess.run([cc, '-Wall', '-Wextra', '-Werror', '-ffunction-sections', '-fdata-sections',
                            '-I' + str(ROOT / 'src'), '-I' + str(ROOT / 'external/jansson'),
                            *(str(ROOT / source) for source in sources), '-Wl,--gc-sections',
                            '-l:' + jansson, '-o', str(exe)], check=True)
            subprocess.run([str(exe), str(ROOT / 'tests/fixtures/browse_home_visionos.json')],
                           check=True, cwd=tmp)
