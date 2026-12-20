import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
GAP_SOURCE = ROOT / "targets/f7/ble_glue/gap.c"

STUB = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define AD_TYPE_MANUFACTURER_SPECIFIC_DATA 0xFF
#define BLE_STATUS_SUCCESS 0
#define FURI_LOG_E(tag, format, ...) ((void)0)
#define furi_check(condition) assert(condition)
typedef int tBleStatus;

typedef struct {
    uint8_t mfg_data[23];
    uint8_t mfg_data_len;
} GapConfig;

typedef struct {
    uint8_t mfg_data_len;
    uint8_t mfg_data[31];
} GapSvc;

typedef struct {
    GapSvc service;
    GapConfig* config;
    uint8_t battery_level;
    bool battery_charging;
} Gap;

static Gap* gap;
static uint8_t pushed[31];
static uint8_t pushed_len;

tBleStatus hci_le_set_scan_response_data(uint8_t length, const uint8_t* data) {
    memcpy(pushed, data, 31); /* Match the STM32WB wrapper's unconditional copy. */
    pushed_len = length;
    return BLE_STATUS_SUCCESS;
}
"""

TEST_MAIN = r"""
int main(void) {
    GapConfig config = {
        .mfg_data = {0x29, 0x0E, 'P', 'Z', 0x01},
        .mfg_data_len = 5,
    };
    Gap instance = {.config = &config, .battery_level = 87, .battery_charging = true};
    gap = &instance;

    gap_rebuild_manufacturer_data();
    const uint8_t expected[] = {0x08, 0xFF, 0x29, 0x0E, 'P', 'Z', 0x01, 87, 0x01};
    assert(instance.service.mfg_data_len == sizeof(expected));
    assert(memcmp(instance.service.mfg_data, expected, sizeof(expected)) == 0);
    for(size_t i = sizeof(expected); i < 31; i++) assert(instance.service.mfg_data[i] == 0);

    gap_push_scan_response();
    assert(pushed_len == sizeof(expected));
    assert(memcmp(pushed, expected, sizeof(expected)) == 0);

    instance.battery_level = 100;
    instance.battery_charging = false;
    gap_rebuild_manufacturer_data();
    assert(instance.service.mfg_data[7] == 100);
    assert(instance.service.mfg_data[8] == 0);

    config.mfg_data_len = 0;
    memset(instance.service.mfg_data, 0xAA, sizeof(instance.service.mfg_data));
    gap_rebuild_manufacturer_data();
    assert(instance.service.mfg_data_len == 0);
    for(size_t i = 0; i < 31; i++) assert(instance.service.mfg_data[i] == 0);

    puts("native GAP telemetry tests passed");
    return 0;
}
"""


class PotenzNativeGapTests(unittest.TestCase):
    def test_firmware_scan_response_builder(self):
        source = GAP_SOURCE.read_text()
        rebuild_start = source.index("static void gap_rebuild_manufacturer_data(void) {")
        rebuild_end = source.index("\n}\n", rebuild_start) + 3
        rebuild = source[rebuild_start:rebuild_end]
        push_start = source.index("static void gap_push_scan_response(void) {")
        push_end = source.index("\n}\n", push_start) + 3
        push = source[push_start:push_end]

        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            c_file = directory / "gap_telemetry_test.c"
            executable = directory / "gap_telemetry_test"
            c_file.write_text(STUB + "\n" + rebuild + "\n" + push + "\n" + TEST_MAIN)
            subprocess.run(
                ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(c_file), "-o", str(executable)],
                check=True,
                cwd=ROOT,
            )
            result = subprocess.run([str(executable)], check=True, capture_output=True, text=True)
            self.assertIn("native GAP telemetry tests passed", result.stdout)


if __name__ == "__main__":
    unittest.main()
