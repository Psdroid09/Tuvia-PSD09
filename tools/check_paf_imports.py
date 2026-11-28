#!/usr/bin/env python3
"""Reject PAF imports that can hijack newlib before the PAF loader runs."""
import argparse
from pathlib import Path
import struct


def unsafe_imports(data):
    if data[:6] != b'\x7fELF\x01\x01':
        raise ValueError('Expected a little-endian ELF32 executable')
    shoff = struct.unpack_from('<I', data, 32)[0]
    shsize, shcount, shstr = struct.unpack_from('<HHH', data, 46)
    sections = [struct.unpack_from('<10I', data, shoff + i * shsize)
                for i in range(shcount)]
    names = sections[shstr]
    names = data[names[4]:names[4] + names[5]]

    def string(table, offset):
        return table[offset:].split(b'\0', 1)[0].decode('ascii')

    violations = []
    for section in sections:
        if section[1] != 2:  # SHT_SYMTAB
            continue
        table = sections[section[6]]
        strings = data[table[4]:table[4] + table[5]]
        for offset in range(section[4], section[4] + section[5], section[9]):
            name, _, _, info, _, index = struct.unpack_from('<IIIBBH', data, offset)
            if info & 15 not in (1, 2):  # Ignore ARM $a/$d mapping symbols.
                continue
            if index >= len(sections):
                continue
            owner = string(names, sections[index][0])
            if 'fstubs.ScePafStdc' not in owner:
                continue
            symbol = string(strings, name)
            # Native PAF entry points use explicit names; generic C/C++ ABI
            # exports must come from newlib/libsupc++, never a deferred module.
            if symbol and not symbol.startswith(('sce_paf_', '_ZN3paf', '_ZNK3paf', '_ZTVN3paf')):
                violations.append(symbol)
    return sorted(set(violations))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf', type=Path)
    args = parser.parse_args()
    violations = unsafe_imports(args.elf.read_bytes())
    if violations:
        parser.exit(1, 'Unsafe deferred PAF runtime imports: ' + ', '.join(violations) + '\n')
    print('PAF/newlib import boundary verified')


if __name__ == '__main__':
    main()
