#include "potenz_monitor.h"

#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_info.h>
#include <furi_hal_rtc.h>
#include <furi_hal_version.h>
#include <gui/potenz_ui.h>
#include <toolbox/version.h>

#include <stdio.h>
#include <string.h>

#define POTENZ_MONITOR_PAGE_COUNT 5
#define POTENZ_MONITOR_TEXT_SIZE  16

typedef enum {
    PotenzMonitorPageOverview,
    PotenzMonitorPagePower,
    PotenzMonitorPageBattery,
    PotenzMonitorPageDevice,
    PotenzMonitorPageFirmware,
} PotenzMonitorPage;

typedef struct {
    PowerInfo power;
    DateTime datetime;
    FS_Error sd_status;
    uint32_t uptime;
    uint16_t api_major;
    uint16_t api_minor;
    uint8_t target;
    bool ble_active;
    char firmware_version[POTENZ_MONITOR_TEXT_SIZE];
    char firmware_origin[POTENZ_MONITOR_TEXT_SIZE];
    char git_hash[POTENZ_MONITOR_TEXT_SIZE];
    uint8_t page;
} PotenzMonitorModel;

struct PotenzMonitor {
    View* view;
};

static void potenz_monitor_copy_text(char* destination, size_t size, const char* source) {
    snprintf(destination, size, "%s", source ? source : "n/a");
}

static void potenz_monitor_format_voltage(char* buffer, size_t size, float voltage) {
    if(voltage < 0.0f) {
        snprintf(buffer, size, "n/a");
        return;
    }

    const uint32_t millivolts = (uint32_t)(voltage * 1000.0f + 0.5f);
    snprintf(
        buffer,
        size,
        "%lu.%03lu V",
        (unsigned long)(millivolts / 1000),
        (unsigned long)(millivolts % 1000));
}

static void potenz_monitor_format_current(char* buffer, size_t size, float current) {
    const int32_t milliamps = (int32_t)(current * 1000.0f);
    snprintf(buffer, size, "%ld mA", (long)milliamps);
}

static void potenz_monitor_format_temperature(char* buffer, size_t size, float temperature) {
    const int32_t tenths = (int32_t)(temperature * 10.0f + (temperature >= 0.0f ? 0.5f : -0.5f));
    const int32_t magnitude = tenths < 0 ? -tenths : tenths;
    snprintf(
        buffer,
        size,
        "%s%ld.%ld",
        tenths < 0 ? "-" : "",
        (long)(magnitude / 10),
        (long)(magnitude % 10));
}

static void potenz_monitor_format_uptime(char* buffer, size_t size, uint32_t uptime) {
    const uint32_t days = uptime / 86400;
    const uint32_t hours = (uptime / 3600) % 24;
    const uint32_t minutes = (uptime / 60) % 60;
    const uint32_t seconds = uptime % 60;

    if(days > 0) {
        snprintf(
            buffer,
            size,
            "%lud %02lu:%02lu:%02lu",
            (unsigned long)days,
            (unsigned long)hours,
            (unsigned long)minutes,
            (unsigned long)seconds);
    } else {
        snprintf(
            buffer,
            size,
            "%02lu:%02lu:%02lu",
            (unsigned long)hours,
            (unsigned long)minutes,
            (unsigned long)seconds);
    }
}

static const char* potenz_monitor_sd_text(FS_Error status) {
    if(status == FSE_OK) return "Ready";
    if(status == FSE_NOT_READY) return "Absent";
    return "Error";
}

static void potenz_monitor_draw_header(Canvas* canvas, const char* title, uint8_t page) {
    char page_text[8];

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 8, title);
    canvas_set_font(canvas, FontSecondary);
    snprintf(page_text, sizeof(page_text), "%u/%u", page + 1, POTENZ_MONITOR_PAGE_COUNT);
    canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, page_text);
    canvas_draw_line(canvas, 0, 11, 127, 11);
}

static void potenz_monitor_draw_footer(Canvas* canvas) {
    canvas_draw_line(canvas, 0, 56, 127, 56);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 63, "< > Pages");
    canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "Back: Menu");
}

static void
    potenz_monitor_draw_row(Canvas* canvas, uint8_t row, const char* label, const char* value) {
    const int32_t y = 19 + row * 8;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, y, label);
    canvas_draw_str_aligned(canvas, 126, y, AlignRight, AlignBottom, value);
}

static void potenz_monitor_draw_overview(Canvas* canvas, const PotenzMonitorModel* model) {
    char percentage[8];
    const uint8_t frame = potenz_ui_frame();
    const char* power_state = model->power.is_charging ?
                                  "Charging" :
                                  (model->power.charge >= 100 ? "Full" : "On battery");

    potenz_monitor_draw_header(canvas, "Potenz Live", model->page);
    potenz_ui_draw_mark(canvas, 4, 15, frame);

    snprintf(percentage, sizeof(percentage), "%u%%", model->power.charge);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str(canvas, 37, 30, percentage);
    potenz_ui_draw_battery(
        canvas, 37, 35, 52, model->power.charge, model->power.is_charging, frame);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 37, 49, power_state);
    canvas_draw_line(canvas, 94, 16, 94, 50);

    canvas_draw_str_aligned(canvas, 111, 21, AlignCenter, AlignBottom, "BLE");
    canvas_draw_str_aligned(
        canvas, 111, 30, AlignCenter, AlignBottom, model->ble_active ? "Active" : "Off");
    canvas_draw_str_aligned(canvas, 111, 39, AlignCenter, AlignBottom, "SD");
    canvas_draw_str_aligned(
        canvas, 111, 49, AlignCenter, AlignBottom, potenz_monitor_sd_text(model->sd_status));
}

static void potenz_monitor_draw_power(Canvas* canvas, const PotenzMonitorModel* model) {
    char value[32];

    potenz_monitor_draw_header(canvas, "Power Rails", model->page);
    potenz_monitor_format_voltage(value, sizeof(value), model->power.voltage_gauge);
    potenz_monitor_draw_row(canvas, 0, "Gauge V", value);
    potenz_monitor_format_current(value, sizeof(value), model->power.current_gauge);
    potenz_monitor_draw_row(canvas, 1, "Gauge I", value);
    potenz_monitor_format_voltage(value, sizeof(value), model->power.voltage_charger);
    potenz_monitor_draw_row(canvas, 2, "Charger V", value);
    potenz_monitor_format_current(value, sizeof(value), model->power.current_charger);
    potenz_monitor_draw_row(canvas, 3, "Charger I", value);
    potenz_monitor_format_voltage(value, sizeof(value), model->power.voltage_vbus);
    potenz_monitor_draw_row(canvas, 4, "USB VBUS", value);
}

static void potenz_monitor_draw_battery(Canvas* canvas, const PotenzMonitorModel* model) {
    char value[40];

    potenz_monitor_draw_header(canvas, "Battery Detail", model->page);
    const char* state = model->power.is_charging ?
                            "Charging" :
                            (model->power.charge >= 100 ? "Full" : "On battery");
    snprintf(value, sizeof(value), "%u%% / %s", model->power.charge, state);
    potenz_monitor_draw_row(canvas, 0, "State", value);

    snprintf(
        value,
        sizeof(value),
        "%u%% / %s",
        model->power.health,
        model->power.gauge_is_ok ? "OK" : "Fault");
    potenz_monitor_draw_row(canvas, 1, "Health", value);

    /* Format the pair without floating-point printf support. */
    char gauge_temperature[16];
    char charger_temperature[16];
    potenz_monitor_format_temperature(
        gauge_temperature, sizeof(gauge_temperature), model->power.temperature_gauge);
    potenz_monitor_format_temperature(
        charger_temperature, sizeof(charger_temperature), model->power.temperature_charger);
    snprintf(value, sizeof(value), "%s / %s C", gauge_temperature, charger_temperature);
    potenz_monitor_draw_row(canvas, 2, "Temp G/C", value);

    snprintf(
        value,
        sizeof(value),
        "%lu/%lu mAh",
        (unsigned long)model->power.capacity_remaining,
        (unsigned long)model->power.capacity_full);
    potenz_monitor_draw_row(canvas, 3, "Capacity", value);
    potenz_monitor_format_voltage(value, sizeof(value), model->power.voltage_battery_charge_limit);
    potenz_monitor_draw_row(canvas, 4, "Charge limit", value);
}

static void potenz_monitor_draw_device(Canvas* canvas, const PotenzMonitorModel* model) {
    char value[32];

    potenz_monitor_draw_header(canvas, "Device Status", model->page);
    snprintf(
        value,
        sizeof(value),
        "%02u:%02u:%02u",
        model->datetime.hour,
        model->datetime.minute,
        model->datetime.second);
    potenz_monitor_draw_row(canvas, 0, "RTC time", value);
    snprintf(
        value,
        sizeof(value),
        "%04u-%02u-%02u",
        model->datetime.year,
        model->datetime.month,
        model->datetime.day);
    potenz_monitor_draw_row(canvas, 1, "RTC date", value);
    potenz_monitor_format_uptime(value, sizeof(value), model->uptime);
    potenz_monitor_draw_row(canvas, 2, "Uptime", value);
    potenz_monitor_draw_row(canvas, 3, "BLE", model->ble_active ? "Active" : "Inactive");
    potenz_monitor_draw_row(canvas, 4, "SD card", potenz_monitor_sd_text(model->sd_status));
}

static void potenz_monitor_draw_firmware(Canvas* canvas, const PotenzMonitorModel* model) {
    char value[24];

    potenz_monitor_draw_header(canvas, "Firmware", model->page);
    potenz_monitor_draw_row(canvas, 0, "Version", model->firmware_version);
    potenz_monitor_draw_row(canvas, 1, "Origin", model->firmware_origin);
    snprintf(value, sizeof(value), "%u.%u", model->api_major, model->api_minor);
    potenz_monitor_draw_row(canvas, 2, "API", value);
    snprintf(value, sizeof(value), "f%u", model->target);
    potenz_monitor_draw_row(canvas, 3, "Target", value);
    potenz_monitor_draw_row(canvas, 4, "Git hash", model->git_hash);
}

static void potenz_monitor_draw_callback(Canvas* canvas, void* context) {
    furi_assert(context);
    const PotenzMonitorModel* model = context;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(model->page) {
    case PotenzMonitorPageOverview:
        potenz_monitor_draw_overview(canvas, model);
        break;
    case PotenzMonitorPagePower:
        potenz_monitor_draw_power(canvas, model);
        break;
    case PotenzMonitorPageBattery:
        potenz_monitor_draw_battery(canvas, model);
        break;
    case PotenzMonitorPageDevice:
        potenz_monitor_draw_device(canvas, model);
        break;
    case PotenzMonitorPageFirmware:
        potenz_monitor_draw_firmware(canvas, model);
        break;
    default:
        potenz_monitor_draw_overview(canvas, model);
        break;
    }

    potenz_monitor_draw_footer(canvas);
}

static bool potenz_monitor_input_callback(InputEvent* event, void* context) {
    furi_assert(context);
    PotenzMonitor* monitor = context;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    int8_t direction = 0;
    if(event->key == InputKeyLeft || event->key == InputKeyUp) {
        direction = -1;
    } else if(event->key == InputKeyRight || event->key == InputKeyDown || event->key == InputKeyOk) {
        direction = 1;
    } else {
        return false;
    }

    with_view_model(
        monitor->view,
        PotenzMonitorModel * model,
        {
            model->page =
                (model->page + POTENZ_MONITOR_PAGE_COUNT + direction) % POTENZ_MONITOR_PAGE_COUNT;
        },
        true);
    return true;
}

PotenzMonitor* potenz_monitor_alloc(void) {
    PotenzMonitor* monitor = malloc(sizeof(PotenzMonitor));
    monitor->view = view_alloc();
    view_set_context(monitor->view, monitor);
    view_allocate_model(monitor->view, ViewModelTypeLocking, sizeof(PotenzMonitorModel));
    view_set_draw_callback(monitor->view, potenz_monitor_draw_callback);
    view_set_input_callback(monitor->view, potenz_monitor_input_callback);

    with_view_model(
        monitor->view,
        PotenzMonitorModel * model,
        { memset(model, 0, sizeof(PotenzMonitorModel)); },
        false);
    return monitor;
}

void potenz_monitor_free(PotenzMonitor* monitor) {
    furi_assert(monitor);
    view_free(monitor->view);
    free(monitor);
}

View* potenz_monitor_get_view(PotenzMonitor* monitor) {
    furi_assert(monitor);
    return monitor->view;
}

void potenz_monitor_refresh(PotenzMonitor* monitor, Power* power, Storage* storage) {
    furi_assert(monitor);
    furi_assert(power);
    furi_assert(storage);

    PotenzMonitorModel sample = {0};
    power_get_info(power, &sample.power);
    furi_hal_rtc_get_datetime(&sample.datetime);
    sample.uptime = furi_get_tick() / furi_kernel_get_tick_frequency();
    sample.ble_active = furi_hal_bt_is_active();
    sample.sd_status = storage_sd_status(storage);
    furi_hal_info_get_api_version(&sample.api_major, &sample.api_minor);

    const Version* version = furi_hal_version_get_firmware_version();
    if(version) {
        sample.target = version_get_target(version);
        potenz_monitor_copy_text(
            sample.firmware_version,
            sizeof(sample.firmware_version),
            version_get_version(version));
        potenz_monitor_copy_text(
            sample.firmware_origin,
            sizeof(sample.firmware_origin),
            version_get_firmware_origin(version));
        const char* git_hash = version_get_githash(version);
        snprintf(
            sample.git_hash,
            sizeof(sample.git_hash),
            "%.10s%s",
            git_hash ? git_hash : "Unknown",
            version_get_dirty_flag(version) ? "*" : "");
    } else {
        potenz_monitor_copy_text(
            sample.firmware_version, sizeof(sample.firmware_version), "Unavailable");
        potenz_monitor_copy_text(
            sample.firmware_origin, sizeof(sample.firmware_origin), "Unknown");
        potenz_monitor_copy_text(sample.git_hash, sizeof(sample.git_hash), "Unknown");
    }

    with_view_model(
        monitor->view,
        PotenzMonitorModel * model,
        {
            const uint8_t page = model->page;
            memcpy(model, &sample, sizeof(PotenzMonitorModel));
            model->page = page;
        },
        true);
}
