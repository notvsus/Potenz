# Potenz releases

## v0.1.0 — first Potenz release

### Interface
- New shared Potenz geometry, focus rails, activity dots, battery bars, and orbital spinner.
- Animated launcher with eased selection transitions and original animated item icons.
- Live desktop dashboard with RTC, date, battery, charging state, and interactive dolphin playback.
- Restyled status rail, submenus, settings lists, frames, scrollbars, progress bars, and loading view.
- Power-efficient timer lifecycles; covered/frozen views stop their animation timers.

### Control Center and tools
- Built-in Potenz Control Center with five live telemetry pages.
- Real power-rail, battery-health, capacity, temperature, USB, storage, BLE, RTC, firmware, target,
  API, and Git information.
- 31 organized launchers for radio, hardware, development, and utility applications.
- 16 diagnostic apps are now normal user-facing applications rather than debug-only deployments.
- Advanced Unleashed applications and all alternative menu-style plugins are source-built into
  the update resources.

### Bluetooth
- Battery percentage and charging flag in versioned Potenz scan-response manufacturer data.
- Serial/RPC and HID profiles supported; configured manufacturer prefixes are preserved.
- Standard GATT Battery Service and BLE RPC behavior retained.
- Queue-based GAP updates, profile-start synchronization, and lifecycle-safe teardown.

### Build and compatibility
- Firmware origin and About screens rebranded Potenz.
- Public GitHub Actions firmware, application, SDK, and unit-test builds.
- Permanent public releases for `potenz-v*` tags with SHA-256 manifests.
- Full updater packaging works from source paths containing spaces.
- Menu-style plugin ABI and 333 ms scroll behavior preserved; exported API remains at 88.39.
- Added USB framebuffer capture, BLE scan/GATT verification, and dependency-free telemetry codec
  utilities with CI unit tests.

HyperBLE remains an independent application and repository.
