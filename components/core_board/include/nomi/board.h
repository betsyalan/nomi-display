#ifndef NOMI_BOARD_H
#define NOMI_BOARD_H

#include "driver/i2c_master.h"
#include "esp_err.h"

/*
 * Return the single shared onboard I2C master bus (GPIO14 SCL / GPIO15 SDA,
 * I2C port 1). The bus is created on first use and reused by all callers.
 * Device speed belongs to each i2c device configuration; this bus does not
 * change device-specific settings.
 */
esp_err_t core_board_i2c_bus(i2c_master_bus_handle_t *out);

#endif
