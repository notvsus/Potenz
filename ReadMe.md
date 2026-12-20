# Potenz OS

**Minimal. Simple. Powerful.** Potenz is an independent Flipper Zero firmware built on
[Unleashed](https://github.com/DarkFlippers/unleashed-firmware), with a new visual system,
live Bluetooth battery telemetry, an integrated control center, and public cloud builds.

Potenz keeps the Unleashed application model, menu-style plugin ABI, BLE RPC protocol,
hardware tools, radio protocols, file formats, and user settings wherever practical. It is
an alternative interface and capability layer—not a rewrite that strands existing apps.

## Highlights

- **Cohesive animated interface** — a shared geometric visual language across the desktop,
  launcher, submenus, settings lists, status rail, loading indicator, scrollbars, frames,
  and progress bars. Motion is eased and restrained rather than a collection of effects.
- **Live desktop dashboard** — local time, date, battery level, charging state, and the
  Potenz mark. Interacting with the desktop still plays the installed dolphin animation.
- **Potenz Control Center** — real-time power, firmware, Bluetooth, RTC, and storage
  telemetry plus one place for advanced hardware and diagnostic tools.
- **BLE battery broadcast** — percentage and charging flags in scan-response manufacturer
  data, in addition to the standard GATT Battery Service and its notifications.
- **Advanced tools included** — Unleashed radio, NFC, RFID, iButton, infrared, GPIO,
  BadUSB/BadKB, U2F, JavaScript, HID, analysis, recovery, and diagnostic capabilities.
- **Permissive by design** — hardware and debug tools are easy to reach. Existing safety
  checks for malformed apps, missing imports, hardware targets, and radio law remain useful.
- **Public build infrastructure** — GitHub-hosted Actions builds update packages, DFU files,
  SDK archives, and unit-test firmware. Tags matching `potenz-v*` create public releases.

## Get Potenz

Download a release from **[github.com/notvsus/Potenz/releases](https://github.com/notvsus/Potenz/releases)**.
Each tagged release contains:

| Asset | Purpose |
| --- | --- |
| `*-update.tar.gz` | Full self-update package; extract its `f7-update-*` directory to `/ext/update/` |
| `*-firmware.dfu` | Raw firmware image for recovery/DFU workflows |
| `*-sdk.zip` | Matching SDK for building compatible external apps |
| `SHA256SUMS` | Integrity hashes for every asset |

Development artifacts are also available from the public **Actions** tab. No account-specific
runner, private staging repository, or paid build service is required.

> Installing firmware can fail or require recovery if interrupted. Use a reliable USB cable,
> keep the battery charged, and verify the SHA-256 hash before flashing.

## Build locally

Install the normal Flipper build prerequisites, then:

```sh
git clone --recursive https://github.com/notvsus/Potenz.git
cd Potenz
./fbt COMPACT=1 DEBUG=0 updater_package
```

The package is written to `dist/f7-C/`. For a checkout using an existing `ufbt` toolchain:

```sh
FBT_TOOLCHAIN_PATH="$HOME/.ufbt" ./fbt COMPACT=1 DEBUG=0 updater_package
```

Useful targets:

```sh
./fbt firmware_all       # firmware and in-tree applications
./fbt faps               # external applications and plugins
./fbt flash_usb          # build and install over USB; close apps on the Flipper first
./fbt lint               # source checks
```

## BLE telemetry

Potenz keeps the standard Battery Service unchanged and adds one manufacturer-specific AD
structure to scan responses for the serial/RPC and HID profiles:

```
AD length | 0xFF | 29 0E | 50 5A 01 | level | flags
            company ID   P  Z  v1   0..100  bit 0: charging
```

The company ID is Flipper Devices `0x0E29` (little-endian). Any pre-existing manufacturer
prefix is preserved; telemetry is appended rather than replacing it. Advertising does not
restart when the battery changes, and connected clients continue to use GATT and BLE RPC as
before. See **[documentation/Potenz.md](documentation/Potenz.md)** for the decoder and update flow.

## Compatibility

- Unleashed applications, FAPs, plugins, resource files, and menu layouts remain supported.
- External menu-style plugins retain their ABI and original 333 ms scroll timing.
- New drawing helpers are firmware-private and do not change the exported SDK.
- BLE Battery Service, RPC, HID, and pairing flows remain in place.
- Apps built for a different major firmware API may still need a rebuild. The existing loader
  warning/Continue flow is retained; bypassing a warning cannot repair missing symbols or an
  incompatible ABI.
- Existing desktop animations remain installed and play on interaction. Passive idle time uses
  the Potenz dashboard.

## HyperBLE

[HyperBLE](https://github.com/notvsus/HyperBLE) is a separate application and repository. It is
not absorbed into Potenz. Build it against the Potenz SDK for the matching API major, then install
it as a normal FAP.

## Responsible use

Potenz exposes powerful radio, hardware, automation, and diagnostic functionality. Use it only
on your own devices and systems you are authorized to test, and follow local radio regulations.
“Permissive” describes access to tools—not a promise that every transmission is legal or safe.

## Credits

Potenz is built on the work of the Flipper Devices firmware team, DarkFlippers/Unleashed,
and their respective contributors. Upstream documentation and protocol references remain in
`documentation/`. Potenz and HyperBLE are independent community projects and are not affiliated
with Flipper Devices.
