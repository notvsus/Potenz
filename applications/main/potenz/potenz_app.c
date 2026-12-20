#include "potenz_monitor.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/view_dispatcher.h>
#include <loader/loader.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

#define POTENZ_MONITOR_REFRESH_MS 500

typedef enum {
    PotenzViewMonitor,
    PotenzViewMainMenu,
    PotenzViewRadioMenu,
    PotenzViewHardwareMenu,
    PotenzViewToolsMenu,
    PotenzViewAbout,
} PotenzView;

typedef enum {
    PotenzEventShowMonitor,
    PotenzEventShowRadioMenu,
    PotenzEventShowHardwareMenu,
    PotenzEventShowToolsMenu,
    PotenzEventShowAbout,
    PotenzEventLaunchBatteryTest,
    PotenzEventLaunchBluetoothDebug,
    PotenzEventLaunchRpcDebug,
    PotenzEventLaunchSubGhzTest,
    PotenzEventLaunchInfraredTest,
    PotenzEventLaunchLfRfidDebug,
    PotenzEventLaunchRemoteAnalyzer,
    PotenzEventLaunchNiceOCode,
    PotenzEventLaunchSecPlusPin,
    PotenzEventLaunchSeedCapturer,
    PotenzEventLaunchSubGhzRawEdit,
    PotenzEventLaunchT5577,
    PotenzEventLaunchMfKey,
    PotenzEventLaunchDisplayTest,
    PotenzEventLaunchKeypadTest,
    PotenzEventLaunchSpeakerDebug,
    PotenzEventLaunchVibroTest,
    PotenzEventLaunchBlinkTest,
    PotenzEventLaunchExpansionTest,
    PotenzEventLaunchAccessor,
    PotenzEventLaunchGpio,
    PotenzEventLaunchUartEcho,
    PotenzEventLaunchUsbMouse,
    PotenzEventLaunchJsRunner,
    PotenzEventLaunchBluetoothRemote,
    PotenzEventLaunchUsbKeyboardMouse,
    PotenzEventLaunchFindMy,
    PotenzEventLaunchSim800,
    PotenzEventLaunchArchive,
    PotenzEventLaunchSystem,
    PotenzEventLaunchAbout,
    PotenzEventLaunchCount,
} PotenzEvent;

typedef struct {
    Gui* gui;
    Power* power;
    Loader* loader;
    Storage* storage;
    ViewDispatcher* view_dispatcher;
    PotenzMonitor* monitor;
    Submenu* main_menu;
    Submenu* radio_menu;
    Submenu* hardware_menu;
    Submenu* tools_menu;
    Widget* about;
    bool monitor_active;
} PotenzApp;

/* These are application names, not app IDs: the loader resolves either. */
static const char* const potenz_launch_names[] = {
    "Battery Test",
    "Bluetooth Debug",
    "RPC Debug",
    "Sub-Ghz test",
    "Infrared Test",
    "LF-RFID Debug",
    "Remote Analyzer",
    "Nice O-Code",
    "Security+ PIN",
    "Seed Capturer",
    "Sub-GHz RAW Edit",
    "T5577",
    "MFKey",
    "Display Test",
    "Keypad Test",
    "Speaker Debug",
    "Vibro Test",
    "Blink Test",
    "Expansion Module Test",
    "Accessor",
    "GPIO",
    "UART Echo",
    "USB Mouse",
    "JS Runner",
    "Bluetooth Remote",
    "USB Keyboard & Mouse",
    "FindMy Flipper",
    "SIM800",
    "Archive",
    "System",
    "About",
};

_Static_assert(
    COUNT_OF(potenz_launch_names) == PotenzEventLaunchCount - PotenzEventLaunchBatteryTest,
    "Every launcher event must have an application name");

static const char potenz_about_text[] = "\e#Potenz Control Center\n"
                                        "Minimal. Simple. Powerful.\n"
                                        "A central hub for live hardware\n"
                                        "telemetry and existing tools.\n"
                                        "The monitor and launcher never\n"
                                        "change power or radio settings.\n"
                                        "\n"
                                        "\e#Navigation\n"
                                        "Left/Right or OK: monitor pages.\n"
                                        "Up/Down: scroll this page.\n"
                                        "Back: return to the main menu.\n"
                                        "\n"
                                        "\e#BLE manufacturer telemetry v1\n"
                                        "Serial + HID profiles place this\n"
                                        "manufacturer payload in BLE scan\n"
                                        "responses (after AD headers):\n"
                                        "\n"
                                        "29 0E 50 5A 01 PP CC\n"
                                        "\n"
                                        "29 0E: Flipper Devices company\n"
                                        "ID 0x0E29, little-endian.\n"
                                        "50 5A: ASCII magic 'PZ'.\n"
                                        "01: telemetry format version 1.\n"
                                        "PP: battery percent, 0-100.\n"
                                        "CC: charging state, 00 or 01.\n"
                                        "\n"
                                        "The final bytes track real power\n"
                                        "data. Charging is reported only\n"
                                        "while the battery is actively\n"
                                        "charging. Telemetry is passive;\n"
                                        "Potenz does not enable BLE or\n"
                                        "change pairing/radio settings.\n"
                                        "\n"
                                        "\e#Open tools\n"
                                        "Launchers open the firmware's\n"
                                        "built-in or installed diagnostic\n"
                                        "applications by their manifest\n"
                                        "names. Missing apps are reported\n"
                                        "by the loader; no test is emulated.\n";

static void potenz_submenu_callback(void* context, uint32_t index) {
    PotenzApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static uint32_t potenz_exit_callback(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t potenz_back_to_main_callback(void* context) {
    PotenzApp* app = context;
    app->monitor_active = false;
    return PotenzViewMainMenu;
}

static void potenz_add_launch_item(PotenzApp* app, Submenu* submenu, PotenzEvent event) {
    furi_assert(event >= PotenzEventLaunchBatteryTest && event < PotenzEventLaunchCount);
    const uint32_t launch_index = event - PotenzEventLaunchBatteryTest;
    submenu_add_item(
        submenu, potenz_launch_names[launch_index], event, potenz_submenu_callback, app);
}

static void potenz_add_navigation_item(
    PotenzApp* app,
    Submenu* submenu,
    const char* label,
    PotenzEvent event) {
    submenu_add_item(submenu, label, event, potenz_submenu_callback, app);
}

static bool potenz_custom_event_callback(void* context, uint32_t event) {
    PotenzApp* app = context;

    switch(event) {
    case PotenzEventShowMonitor:
        /* Sampling can wait on services, so it runs here, never in a draw callback. */
        potenz_monitor_refresh(app->monitor, app->power, app->storage);
        app->monitor_active = true;
        view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewMonitor);
        return true;
    case PotenzEventShowRadioMenu:
        view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewRadioMenu);
        return true;
    case PotenzEventShowHardwareMenu:
        view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewHardwareMenu);
        return true;
    case PotenzEventShowToolsMenu:
        view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewToolsMenu);
        return true;
    case PotenzEventShowAbout:
        view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewAbout);
        return true;
    default:
        break;
    }

    if(event >= PotenzEventLaunchBatteryTest && event < PotenzEventLaunchCount) {
        const uint32_t launch_index = event - PotenzEventLaunchBatteryTest;
        app->monitor_active = false;
        /* Detached launch avoids waiting on the child while this dispatcher exits. */
        loader_start_detached_with_gui_error(app->loader, potenz_launch_names[launch_index], NULL);
        view_dispatcher_stop(app->view_dispatcher);
        return true;
    }

    return false;
}

static void potenz_tick_callback(void* context) {
    PotenzApp* app = context;
    if(app->monitor_active) {
        potenz_monitor_refresh(app->monitor, app->power, app->storage);
    }
}

static void potenz_add_child_view(PotenzApp* app, PotenzView view_id, View* view) {
    view_set_previous_callback(view, potenz_back_to_main_callback);
    view_dispatcher_add_view(app->view_dispatcher, view_id, view);
}

static PotenzApp* potenz_app_alloc(void) {
    PotenzApp* app = calloc(1, sizeof(PotenzApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->power = furi_record_open(RECORD_POWER);
    app->loader = furi_record_open(RECORD_LOADER);
    app->storage = furi_record_open(RECORD_STORAGE);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, potenz_custom_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, potenz_tick_callback, POTENZ_MONITOR_REFRESH_MS);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->monitor = potenz_monitor_alloc();
    potenz_add_child_view(app, PotenzViewMonitor, potenz_monitor_get_view(app->monitor));

    app->main_menu = submenu_alloc();
    submenu_set_header(app->main_menu, "POTENZ");
    potenz_add_navigation_item(app, app->main_menu, "Live Monitor", PotenzEventShowMonitor);
    potenz_add_navigation_item(app, app->main_menu, "Radio & Power", PotenzEventShowRadioMenu);
    potenz_add_navigation_item(app, app->main_menu, "Hardware Tests", PotenzEventShowHardwareMenu);
    potenz_add_navigation_item(app, app->main_menu, "Tools & Apps", PotenzEventShowToolsMenu);
    potenz_add_navigation_item(app, app->main_menu, "About Potenz", PotenzEventShowAbout);
    view_set_previous_callback(submenu_get_view(app->main_menu), potenz_exit_callback);
    view_dispatcher_add_view(
        app->view_dispatcher, PotenzViewMainMenu, submenu_get_view(app->main_menu));

    app->radio_menu = submenu_alloc();
    submenu_set_header(app->radio_menu, "Radio & Power");
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchBatteryTest);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchBluetoothDebug);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchRpcDebug);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchSubGhzTest);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchInfraredTest);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchLfRfidDebug);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchRemoteAnalyzer);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchNiceOCode);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchSecPlusPin);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchSeedCapturer);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchSubGhzRawEdit);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchT5577);
    potenz_add_launch_item(app, app->radio_menu, PotenzEventLaunchMfKey);
    potenz_add_child_view(app, PotenzViewRadioMenu, submenu_get_view(app->radio_menu));

    app->hardware_menu = submenu_alloc();
    submenu_set_header(app->hardware_menu, "Hardware Tests");
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchDisplayTest);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchKeypadTest);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchSpeakerDebug);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchVibroTest);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchBlinkTest);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchExpansionTest);
    potenz_add_launch_item(app, app->hardware_menu, PotenzEventLaunchAccessor);
    potenz_add_child_view(app, PotenzViewHardwareMenu, submenu_get_view(app->hardware_menu));

    app->tools_menu = submenu_alloc();
    submenu_set_header(app->tools_menu, "Tools & Apps");
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchGpio);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchUartEcho);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchUsbMouse);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchJsRunner);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchBluetoothRemote);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchUsbKeyboardMouse);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchFindMy);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchSim800);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchArchive);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchSystem);
    potenz_add_launch_item(app, app->tools_menu, PotenzEventLaunchAbout);
    potenz_add_child_view(app, PotenzViewToolsMenu, submenu_get_view(app->tools_menu));

    app->about = widget_alloc();
    widget_add_text_scroll_element(app->about, 0, 0, 128, 64, potenz_about_text);
    potenz_add_child_view(app, PotenzViewAbout, widget_get_view(app->about));

    return app;
}

static void potenz_app_free(PotenzApp* app) {
    furi_assert(app);

    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewMonitor);
    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewMainMenu);
    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewRadioMenu);
    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewHardwareMenu);
    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewToolsMenu);
    view_dispatcher_remove_view(app->view_dispatcher, PotenzViewAbout);

    potenz_monitor_free(app->monitor);
    submenu_free(app->main_menu);
    submenu_free(app->radio_menu);
    submenu_free(app->hardware_menu);
    submenu_free(app->tools_menu);
    widget_free(app->about);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_LOADER);
    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t potenz_app(void* argument) {
    UNUSED(argument);

    PotenzApp* app = potenz_app_alloc();
    view_dispatcher_switch_to_view(app->view_dispatcher, PotenzViewMainMenu);
    view_dispatcher_run(app->view_dispatcher);
    potenz_app_free(app);
    return 0;
}
