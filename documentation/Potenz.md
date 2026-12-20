# Potenz architecture and protocols

## Visual system

`applications/services/gui/potenz_ui.h` contains firmware-private, header-only drawing
primitives. Keeping them private avoids expanding the exported FAP API. All animation is
scheduled by the view that owns it:

| Surface | Refresh owner | Behavior |
| --- | --- | --- |
| Built-in launcher | Private 80 ms animation timer | Eased selection movement, focus rail, existing animated icons |
| External menu styles | Existing 333 ms scroll timer | Original plugin ABI and timing |
| Desktop | Private 80 ms UI timer, stopped when frozen/covered | Dashboard mark, sweep, activity dots, charge animation |
| Submenus/settings | Existing view enter/exit lifecycle | Focus transitions and small direction cues |
| Loading | Private 80 ms timer | Potenz orbital spinner; progress reported by the caller |
| Status battery | Existing one-second power tick | Low-power charging heartbeat |

Timers stop when their view exits. Potenz does not add a global permanent high-frequency GUI
redraw loop.

The desktop obtains `PowerInfo` on the desktop dispatcher thread and caches the percentage and
charging state in the animation model. Power-gauge I²C transactions never run in a canvas draw
callback or a FreeRTOS timer callback.

## BLE battery telemetry v1

### Wire format

Potenz serial/RPC and HID profiles configure this manufacturer prefix:

| Offset | Bytes | Meaning |
| --- | --- | --- |
| 0..1 | `29 0E` | Flipper Devices company ID `0x0E29`, little-endian |
| 2..3 | `50 5A` | ASCII `PZ` |
| 4 | `01` | Potenz telemetry format version |

GAP appends two bytes while preserving the complete prefix:

| Relative offset | Type | Meaning |
| --- | --- | --- |
| prefix + 0 | `uint8` | Battery percentage, clamped to 0–100 |
| prefix + 1 | bitfield | Bit 0 = charging; bits 1–7 reserved and zero |

With the standard five-byte prefix, the full AD payload is:

```text
08 FF 29 0E 50 5A 01 <level> <flags>
```

`08` is the AD length (the following eight bytes), and `FF` is
`AD_TYPE_MANUFACTURER_SPECIFIC_DATA`. The bytes after the AD type are what most host APIs
expose as manufacturer data.

Example at 87% while charging:

```python
packet = bytes.fromhex("08 FF 29 0E 50 5A 01 57 01")
manufacturer = packet[2:]
assert manufacturer[:2] == b"\x29\x0e"
assert manufacturer[2:5] == b"PZ\x01"
level = manufacturer[5]
charging = bool(manufacturer[6] & 1)
assert (level, charging) == (87, True)
```

### Update path

```text
Power service event
  -> BT service message queue
  -> furi_hal_bt_update_battery_level()/furi_hal_bt_update_power_state()
       -> standard GATT Battery Service (unchanged)
       -> GAP command queue
            -> BleGapDriver thread
            -> rebuild one complete manufacturer AD element
            -> update scan response only while advertising
```

The cached value is restored after profile starts and reconnects. Updates while idle or
connected change only the cache; the next advertising start publishes them. Battery changes
do not stop/restart advertising and are independent of RPC ownership.

The GAP scan-response buffer is 31 bytes and fully initialized before every HCI write. This is
required because the STM32WB `hci_le_set_scan_response_data()` wrapper copies all 31 bytes
regardless of the declared payload length.

Profiles without a manufacturer prefix remain unchanged. Third-party profiles with a prefix
get the two appended bytes without losing their original data.

### Standard Battery Service

Connected clients can still use Bluetooth SIG Battery Service `0x180F`:

- Battery Level `0x2A19`: read/notify, 0–100.
- Power State `0x2A1A`: read/notify, including charging and discharging state.

Advertising is primarily useful to scanners and reconnecting companions; it does not replace
GATT notifications for a connected client.

## Control Center

The Control Center samples power and system data on its dispatcher thread, never in its draw
callback. Its launcher uses the normal Loader service, so application manifests, imports,
hardware checks, and API diagnostics remain authoritative.

## Public builds

`.github/workflows/pr-build.yml` runs on GitHub-hosted `ubuntu-latest` runners for dev pushes,
pull requests, manual dispatches, and `potenz-v*` tags. Firmware, SDK, and unit-test packages are
public Actions artifacts. A tag-only job with narrowly scoped `contents: write` permission
publishes the exact firmware artifact as permanent GitHub release assets.

## Development capture utility

`scripts/potenz_screen.py` captures the physical framebuffer over USB RPC and can send navigation
keys. It requires `pyserial`, `pillow`, and Python protobuf modules generated from
`assets/protobuf/`:

```sh
python3 -m pip install --target /tmp/opencode/potenz-python grpcio-tools pyserial pillow
PYTHONPATH=/tmp/opencode/potenz-python python3 -m grpc_tools.protoc \
  -I assets/protobuf --python_out=/tmp/opencode/potenz-python assets/protobuf/*.proto
PYTHONPATH=/tmp/opencode/potenz-python python3 scripts/potenz_screen.py \
  --keys OK --out /tmp/opencode/potenz-menu.png
```

## BLE hardware verification

With `bleak` installed, the verification utility actively scans for the Potenz prefix and can
also read the standard GATT characteristics:

```sh
python3 -m pip install --target /tmp/opencode/potenz-python bleak
PYTHONPATH=/tmp/opencode/potenz-python python3 scripts/potenz_ble_scan.py --timeout 20 --gatt
```

It exits nonzero when no valid Potenz telemetry arrives, prints the exact manufacturer bytes,
and compares advertised and GATT percentages when `--gatt` is requested. Pair the host first if
its platform requires authenticated Battery Service reads.
