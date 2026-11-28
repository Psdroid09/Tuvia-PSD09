"""Fix the wstring lengths psp2cxml-tool writes into an RCO and its string sets.

psp2cxml-tool stores each wstring attribute's length from the UTF-8 byte
count of the XML text instead of its UTF-16 size. ASCII text happens to come
out right; any string with another character gets a length that runs past its
end, and PAF's Plugin::GetString then rejects it (on the device 01.56/01.57
loaded 14 of 187 Traditional Chinese strings). The text itself and its
terminating zero are written correctly, so the length is recomputed from the
text in place. The file keeps its size.

Usage: python tools/fix_cxml_wstrings.py path/to/vitube.rco
"""
import struct
import sys
from pathlib import Path

WSTRING, FILE = 4, 8
MAGICS = (b'RCOF', b'RCSF')


def tables(buf, base):
    fields = struct.unpack_from('<18I', buf, base + 8)
    names = ['tree', 'idstr', 'idint', 'string', 'wstring', 'hash', 'intarr', 'floatarr', 'file']
    return {name: (fields[i * 2], fields[i * 2 + 1]) for i, name in enumerate(names)}


def fix(buf, base=0):
    """Fixes one CXML document at buf[base:]; returns (fixed, embedded documents fixed)."""
    assert bytes(buf[base:base + 4]) in MAGICS, 'not a CXML document'
    t = tables(buf, base)
    tree_off, tree_size = t['tree']
    wstr_off, wstr_size = t['wstring']
    file_off = t['file'][0]
    fixed = nested = 0
    pos = 0
    while pos < tree_size:
        nattr = struct.unpack_from('<i', buf, base + tree_off + pos + 4)[0]
        for i in range(nattr):
            attr = base + tree_off + pos + 28 + i * 16
            _, kind, a, b = struct.unpack_from('<IIII', buf, attr)
            if kind == WSTRING and wstr_size:
                start = base + wstr_off + a * 2
                end = start
                limit = base + wstr_off + wstr_size
                while end + 1 < limit and (buf[end] or buf[end + 1]):
                    end += 2
                if end - start != b:
                    struct.pack_into('<I', buf, attr + 12, end - start)
                    fixed += 1
            elif kind == FILE:
                inner = base + file_off + a
                if bytes(buf[inner:inner + 4]) in MAGICS:
                    inner_fixed, _ = fix(buf, inner)
                    fixed += inner_fixed
                    nested += 1
        pos += 28 + nattr * 16
    return fixed, nested


def main(path):
    data = bytearray(Path(path).read_bytes())
    fixed, nested = fix(data)
    Path(path).write_bytes(data)
    print('%s: fixed %d wstring length(s) in the RCO and %d string set(s)' % (path, fixed, nested))


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
