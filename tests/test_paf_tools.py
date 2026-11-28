"""Verify the bootstrap's import ABI database without a Vita or host compiler."""
import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('bootstrap_paf',
    Path(__file__).resolve().parents[1] / 'tools/bootstrap_paf.py')
bootstrap = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(bootstrap)


class ImportDatabaseTests(unittest.TestCase):
    def convert(self, source):
        # Keep test scratch on the project's volume (the system disk may be full).
        scratch = Path(__file__).resolve().parents[1] / 'build/tmp'
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            root = Path(directory)
            (root / 'ScePafTest.emd').write_text(source, encoding='utf-8')
            return bootstrap.emd_yaml(root)

    def test_suffix_byte_order_and_explicit_override(self):
        result = self.convert('''emd: 1
Library: ScePafTest libnamenid: 0x12345678
Library: ScePafTest nidsuffix: "PAF"
Library: ScePafTest function: example
Library: ScePafTest variable: data
Library: ScePafTest nidvalue: 0xABCDEF01 // explicit reverse-engineered NID
''')
        nid = int.from_bytes(hashlib.sha1(b'examplePAF').digest()[:4], 'little')
        self.assertIn(f'example: 0x{nid:08X}', result)
        self.assertIn('data: 0xABCDEF01', result)
        self.assertIn('nid: 0x12345678', result)
        self.assertIn('        variables:', result)

    def test_library_suffix_does_not_leak(self):
        result = self.convert('''Library: A libnamenid: 0x1
Library: A nidsuffix: "PAF"
Library: A function: first
Library: B libnamenid: 0x2
Library: B function: second
''')
        nid = int.from_bytes(hashlib.sha1(b'second').digest()[:4], 'little')
        self.assertIn(f'second: 0x{nid:08X}', result)

    def test_malformed_override_fails_closed(self):
        with self.assertRaises(ValueError):
            self.convert('Library: A libnamenid: 0x1\nLibrary: A nidvalue: 0x2')

    def test_inline_nid_override(self):
        result = self.convert('Library: A libnamenid: 0x1\n'
                              'Library: A function: symbol nidvalue: 0x12345678')
        self.assertIn('symbol: 0x12345678', result)
        self.assertNotIn('symbol nidvalue', result)

    def test_paf_must_not_supply_newlib_startup_functions(self):
        result = self.convert('''Library: ScePafStdc libnamenid: 0xA7D28DAE
Library: ScePafStdc nidsuffix: "PAF"
Library: ScePafStdc function: memset
Library: ScePafStdc function: memcpy
Library: ScePafStdc function: exit
Library: ScePafStdc function: _Znwj
Library: ScePafStdc function: __cxa_atexit
Library: ScePafStdc function: sce_paf_memset
Library: ScePafStdc function: sce_paf_malloc
''')
        self.assertIn('sce_paf_memset:', result)
        self.assertIn('sce_paf_malloc:', result)
        for symbol in ('memset', 'memcpy', 'exit', '_Znwj', '__cxa_atexit'):
            self.assertNotIn('          ' + symbol + ':', result)


if __name__ == '__main__':
    unittest.main()
