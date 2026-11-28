"""The RCO build corrects the wstring lengths psp2cxml-tool gets wrong."""
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import fix_cxml_wstrings  # noqa: E402


def string_set(texts, wrong_lengths):
    """A minimal RCSF document: a stringset root with one string per text."""
    wstr = b''
    offsets = []
    for text in texts:
        offsets.append(len(wstr) // 2)
        wstr += text.encode('utf-16le') + b'\0\0'
    root = struct.pack('<Iiiiiii', 0, 0, -1, -1, -1, 28 if texts else -1, -1)
    tree = bytearray(root)
    for i, (text, length) in enumerate(zip(texts, wrong_lengths)):
        here = len(tree)
        nxt = here + 28 + 16 if i + 1 < len(texts) else -1
        tree += struct.pack('<Iiiiiii', 0, 1, 0, -1, nxt, -1, -1)
        tree += struct.pack('<IIII', 0, fix_cxml_wstrings.WSTRING, offsets[i], length)
    header = b'RCSF' + struct.pack('<I', 0x110)
    tree_off = 0x50
    wstr_off = tree_off + len(tree)
    tables = [tree_off, len(tree), 0, 0, 0, 0, 0, 0, wstr_off, len(wstr), 0, 0, 0, 0, 0, 0, 0, 0]
    doc = bytearray(header + struct.pack('<18I', *tables))
    doc += b'\0' * (tree_off - len(doc)) + tree + wstr
    return doc


def lengths(doc, count):
    return [struct.unpack_from('<I', doc, 0x50 + 28 + i * 44 + 28 + 12)[0] for i in range(count)]


class CxmlWstringTests(unittest.TestCase):
    def test_lengths_are_recomputed_from_the_text(self):
        texts = ['Retry', '重試', 'Paramètres', 'a😀b']
        # What psp2cxml-tool writes: twice the UTF-8 byte count.
        doc = string_set(texts, [len(t.encode('utf8')) * 2 for t in texts])
        self.assertNotEqual(lengths(doc, 4), [len(t.encode('utf-16le')) for t in texts])
        fixed, _ = fix_cxml_wstrings.fix(doc)
        self.assertEqual(fixed, 3)  # ASCII was already right
        self.assertEqual(lengths(doc, 4), [len(t.encode('utf-16le')) for t in texts])
        # Running it again changes nothing.
        self.assertEqual(fix_cxml_wstrings.fix(doc)[0], 0)

    def test_the_build_runs_it_after_compiling(self):
        cmake = (ROOT / 'cmake/Paf.cmake').read_text(encoding='utf8')
        compile_at = cmake.index('COMMAND "${VITUBE_CXML_TOOL}"')
        fix_at = cmake.index('tools/fix_cxml_wstrings.py')
        copy_at = cmake.index('"${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.rco" "${VITUBE_PAF_RESOURCE}"')
        self.assertLess(compile_at, fix_at)
        self.assertLess(fix_at, copy_at)


if __name__ == '__main__':
    unittest.main()
