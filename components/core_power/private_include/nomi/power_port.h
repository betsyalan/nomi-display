#ifndef NOMI_POWER_PORT_H
#define NOMI_POWER_PORT_H

#include <stdbool.h>

#include "esp_err.h"

esp_err_t core_power_port_init(void);
bool core_power_port_shutdown_available(void);
esp_err_t core_power_port_shutdown(void);
esp_err_t core_power_port_restart(void);

#endif
