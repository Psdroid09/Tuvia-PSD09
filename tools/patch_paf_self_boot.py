#!/usr/bin/env python3
"""Set the SELF boot attribute that vita-make-fself omits with MEMSIZE=0."""
import argparse
from pathlib import Path
import struct


def set_boot_attribute(data, attribute):
    if len(data) < 0x80 or data[:4] != b"SCE\0":
        raise ValueError("Expected a complete SCE SELF header")
    if not 0 <= attribute <= 0xFFFFFFFF:
        raise ValueError("Boot attribute must be a uint32")
    offset, length = struct.unpack_from("<QQ", data, 0x68)
    end = offset + length
    if offset < 0x80 or end > len(data):
        raise ValueError("SELF control table is outside the file")
    result = bytearray(data)
    while offset < end:
        if offset + 16 > end:
            raise ValueError("Truncated SELF control header")
        kind, size = struct.unpack_from("<II", data, offset)
        if size < 16 or offset + size > end:
            raise ValueError("Invalid SELF control record length")
        if kind == 6:
            if size < 0x110 or struct.unpack_from("<I", data, offset + 16)[0] != 1:
                raise ValueError("Invalid SELF boot-parameter record")
            struct.pack_into("<I", result, offset + 20, attribute)
            return bytes(result)
        offset += size
    raise ValueError("SELF has no boot-parameter record")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--attribute", type=lambda value: int(value, 0), required=True)
    args = parser.parse_args()
    patched = set_boot_attribute(args.source.read_bytes(), args.attribute)
    if not args.output.exists() or args.output.read_bytes() != patched:
        args.output.write_bytes(patched)
    print(f"SELF boot attribute verified: 0x{args.attribute:08x}")


if __name__ == "__main__":
    main()
