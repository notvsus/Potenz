import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from scripts.potenz_telemetry import decode_manufacturer_data, decode_scan_response


class PotenzTelemetryTests(unittest.TestCase):
    def test_bleak_payload_charging(self):
        decoded = decode_manufacturer_data({0x0E29: b"PZ\x01\x57\x01"})
        self.assertIsNotNone(decoded)
        self.assertEqual(decoded["version"], 1)
        self.assertEqual(decoded["battery_percent"], 87)
        self.assertTrue(decoded["charging"])
        self.assertEqual(decoded["reserved_flags"], 0)

    def test_complete_ad_structure(self):
        decoded = decode_scan_response(bytes.fromhex("08 FF 29 0E 50 5A 01 64 00"))
        self.assertIsNotNone(decoded)
        self.assertEqual(decoded["battery_percent"], 100)
        self.assertFalse(decoded["charging"])

    def test_rejects_other_company_and_bad_magic(self):
        self.assertIsNone(decode_manufacturer_data({0xFFFF: b"PZ\x01\x57\x01"}))
        self.assertIsNone(decode_manufacturer_data({0x0E29: b"nope"}))
        self.assertIsNone(decode_manufacturer_data({0x0E29: b"PZ\x01\x57"}))

    def test_rejects_truncated_or_non_manufacturer_ad(self):
        self.assertIsNone(decode_scan_response(b""))
        self.assertIsNone(decode_scan_response(bytes.fromhex("02 01 06")))
        self.assertIsNone(decode_scan_response(bytes.fromhex("08 FF 29 0E 50")))


if __name__ == "__main__":
    unittest.main()
