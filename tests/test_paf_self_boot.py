"""Check the minimal SELF change used for NetStream-compatible boot metadata."""
import importlib.util
from pathlib import Path
import struct
import unittest

SPEC = importlib.util.spec_from_file_location("patch_paf_self_boot",
    Path(__file__).resolve().parents[1] / "tools/patch_paf_self_boot.py")
patch = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(patch)


def sample():
    data = bytearray(0x80 + 0x110 + 12)
    data[:4] = b"SCE\0"
    struct.pack_into("<QQ", data, 0x68, 0x80, 0x110)
    struct.pack_into("<IIQI", data, 0x80, 6, 0x110, 1, 1)
    data[-12:] = b"payload-data"
    return data


class SelfBootTests(unittest.TestCase):
    def test_sets_attribute_with_zero_budget_and_preserves_every_other_byte(self):
        data = sample()
        result = patch.set_boot_attribute(data, 2)
        self.assertEqual(struct.unpack_from("<I", result, 0x94)[0], 2)
        self.assertEqual(result[:0x94], data[:0x94])
        self.assertEqual(result[0x98:], data[0x98:])
        self.assertEqual(struct.unpack_from("<II", result, 0x98), (0, 0))
        self.assertEqual(patch.set_boot_attribute(result, 2), result)

    def test_rejects_invalid_or_missing_control_records(self):
        invalid = [b"", bytes(0x100)]
        for offset, value in [(0x68, 0xFFFF), (0x70, 8), (0x84, 0x1000), (0x90, 0)]:
            data = sample()
            struct.pack_into("<I", data, offset, value)
            invalid.append(data)
        data = sample()
        struct.pack_into("<I", data, 0x80, 5)
        invalid.append(data)
        for data in invalid:
            with self.subTest(data=data[:16]):
                with self.assertRaises(ValueError):
                    patch.set_boot_attribute(data, 2)
