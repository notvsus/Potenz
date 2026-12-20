#pragma once

#include <gui/view.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

typedef struct PotenzMonitor PotenzMonitor;

PotenzMonitor* potenz_monitor_alloc(void);
void potenz_monitor_free(PotenzMonitor* monitor);
View* potenz_monitor_get_view(PotenzMonitor* monitor);

/* Called from the application thread by ViewDispatcher's tick handler. */
void potenz_monitor_refresh(PotenzMonitor* monitor, Power* power, Storage* storage);
