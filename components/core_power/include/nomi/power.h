#ifndef NOMI_POWER_H
#define NOMI_POWER_H

#include <stdbool.h>

#include "nomi/errors.h"

/* System power controls. Not exported through app_sdk; Shell owns the
   restart/shutdown fallback entry points. */
esp_err_t core_power_init(void);
bool core_power_shutdown_available(void);
esp_err_t core_power_shutdown(void);
esp_err_t core_power_restart(void);

#endif
