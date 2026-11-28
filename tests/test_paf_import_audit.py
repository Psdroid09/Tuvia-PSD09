"""ELF-level regression coverage for premature deferred-runtime calls."""
import importlib.util
from pathlib import Path
import struct
import unittest

SPEC = importlib.util.spec_from_file_location('check_paf_imports',
    Path(__file__).resolve().parents[1] / 'tools/check_paf_imports.py')
audit = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(audit)


def elf_with_symbols(symbols):
    # Minimal valid ELF32 with shstrtab, strtab, symtab, a PAF stub section
    # and normal executable code. Entries: (name, symbol type, owner index).
    names = b'\0.shstrtab\0.strtab\0.symtab\0.vitalink.fstubs.ScePafStdc\0.text\0'
    strings = b'\0'
    entries = bytearray(16)
    for name, kind, owner in symbols:
        offset = len(strings)
        strings += name.encode() + b'\0'
        entries += struct.pack('<IIIBBH', offset, 0, 4, 0x10 | kind, 0, owner)
    payload = bytearray(52)
    sections = [(0,) * 10]
    for name, kind, data, link, entsize in [
        (b'.shstrtab', 3, names, 0, 0),
        (b'.strtab', 3, strings, 0, 0),
        (b'.symtab', 2, entries, 2, 16),
        (b'.vitalink.fstubs.ScePafStdc', 1, bytes(16), 0, 0),
        (b'.text', 1, bytes(16), 0, 0),
    ]:
        sections.append((names.index(name), kind, 0, 0, len(payload), len(data), link, 0, 4, entsize))
        payload += data
    shoff = len(payload)
    for section in sections:
        payload += struct.pack('<10I', *section)
    struct.pack_into('<16sHHIIIIIHHHHHH', payload, 0,
        b'\x7fELF\x01\x01\x01' + bytes(9), 2, 40, 1, 0, 0, shoff,
        0, 52, 0, 0, 40, len(sections), 1)
    return payload


class StartupImportAuditTests(unittest.TestCase):
    def test_rejects_the_crashing_startup_binding(self):
        self.assertEqual(audit.unsafe_imports(elf_with_symbols([
            ('memset', 2, 4), ('exit', 2, 4)])), ['exit', 'memset'])

    def test_accepts_local_libc_and_explicit_paf_functions(self):
        self.assertEqual(audit.unsafe_imports(elf_with_symbols([
            ('memset', 2, 5), ('exit', 2, 5), ('sce_paf_memset', 2, 4),
            ('sce_paf_malloc', 2, 4), ('$a', 0, 4), ('$d', 0, 4)])), [])

    def test_rejects_non_elf_input(self):
        with self.assertRaises(ValueError):
            audit.unsafe_imports(b'not an ELF file')


if __name__ == '__main__':
    unittest.main()
