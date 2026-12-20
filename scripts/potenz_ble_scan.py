#!/usr/bin/env python3
"""Verify Potenz BLE battery advertisements and, optionally, standard GATT reads."""
import argparse
import asyncio
import json
import sys

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

try:
    from scripts.potenz_telemetry import decode_manufacturer_data as decode
except ImportError:
    from potenz_telemetry import decode_manufacturer_data as decode
BATTERY_LEVEL_UUID = "00002a19-0000-1000-8000-00805f9b34fb"
POWER_STATE_UUID = "00002a1a-0000-1000-8000-00805f9b34fb"


async def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--timeout", type=float, default=20.0)
    parser.add_argument(
        "--gatt", action="store_true", help="Also connect and read Battery Service"
    )
    parser.add_argument("--json", action="store_true", dest="json_output")
    args = parser.parse_args()
    found = asyncio.Event()
    result = {}

    def callback(device, advertisement):
        decoded = decode(advertisement.manufacturer_data)
        if decoded is None or found.is_set():
            return
        decoded.update(
            {
                "address": device.address,
                "name": device.name or advertisement.local_name or "",
                "rssi": advertisement.rssi,
            }
        )
        result.update(decoded)
        found.set()

    scanner = BleakScanner(detection_callback=callback, scanning_mode="active")
    async with scanner:
        try:
            await asyncio.wait_for(found.wait(), timeout=args.timeout)
        except TimeoutError:
            print("No Potenz telemetry advertisement found", file=sys.stderr)
            return 2

    if args.gatt:
        async with BleakClient(result["address"], timeout=args.timeout) as client:
            level = await client.read_gatt_char(BATTERY_LEVEL_UUID)
            power_state = await client.read_gatt_char(POWER_STATE_UUID)
            result["gatt_battery_percent"] = level[0]
            result["gatt_power_state"] = power_state[0]
            result["gatt_matches"] = level[0] == result["battery_percent"]

    if args.json_output:
        print(json.dumps(result, sort_keys=True))
    else:
        print(f"{result['name']} ({result['address']}) RSSI {result['rssi']} dBm")
        print(f"Battery: {result['battery_percent']}%  charging={result['charging']}")
        print(f"Manufacturer: {result['raw']}")
        if "gatt_matches" in result:
            print(
                f"GATT Battery Level: {result['gatt_battery_percent']}%  match={result['gatt_matches']}"
            )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(asyncio.run(main()))
    except (BleakError, OSError) as error:
        print(f"Bluetooth error: {error}", file=sys.stderr)
        raise SystemExit(1)
