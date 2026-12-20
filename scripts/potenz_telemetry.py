"""Potenz BLE telemetry v1 codec with no third-party dependencies."""

from typing import Mapping, Optional

POTENZ_COMPANY_ID = 0x0E29
POTENZ_MAGIC = b"PZ\x01"


def decode_manufacturer_data(manufacturer_data: Mapping[int, bytes]) -> Optional[dict]:
    """Decode Bleak-style manufacturer data (company ID excluded from value)."""
    raw = manufacturer_data.get(POTENZ_COMPANY_ID)
    if raw is None or len(raw) < 5 or not raw.startswith(POTENZ_MAGIC):
        return None
    return {
        "company_id": "0x0E29",
        "version": raw[2],
        "battery_percent": raw[3],
        "charging": bool(raw[4] & 1),
        "reserved_flags": raw[4] >> 1,
        "raw": raw.hex(" "),
    }


def decode_scan_response(packet: bytes) -> Optional[dict]:
    """Decode a complete Potenz manufacturer AD structure, including AD headers."""
    if len(packet) < 9 or packet[0] + 1 > len(packet) or packet[1] != 0xFF:
        return None
    manufacturer = packet[2 : packet[0] + 1]
    if len(manufacturer) < 7:
        return None
    company_id = manufacturer[0] | (manufacturer[1] << 8)
    return decode_manufacturer_data({company_id: manufacturer[2:]})
