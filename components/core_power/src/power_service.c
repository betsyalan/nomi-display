#include <stdbool.h>

#include "nomi/power.h"
#include "nomi/power_port.h"

static bool g_ready;

esp_err_t core_power_init(void)
{
    g_ready = false;
    esp_err_t error = core_power_port_init();
    if (error != ESP_OK) {
        return error;
    }
    g_ready = true;
    return ESP_OK;
}

bool core_power_shutdown_available(void)
{
    return g_ready && core_power_port_shutdown_available();
}

esp_err_t core_power_shutdown(void)
{
    if (!core_power_shutdown_available()) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    return core_power_port_shutdown();
}

esp_err_t core_power_restart(void)
{
    return core_power_port_restart();
}
