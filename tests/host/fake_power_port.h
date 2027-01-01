#ifndef FAKE_POWER_PORT_H
#define FAKE_POWER_PORT_H

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

void fake_power_port_reset(void);
void fake_power_port_set_init(esp_err_t error);
void fake_power_port_set_available(bool available);
void fake_power_port_set_shutdown_result(esp_err_t error);
void fake_power_port_set_restart_result(esp_err_t error);
size_t fake_power_port_shutdown_calls(void);
size_t fake_power_port_restart_calls(void);

#endif
