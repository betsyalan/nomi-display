#include "fake_power_port.h"

#include "nomi/power_port.h"

static esp_err_t s_init_result;
static bool s_available;
static esp_err_t s_shutdown_result;
static esp_err_t s_restart_result;
static size_t s_shutdown_calls;
static size_t s_restart_calls;

void fake_power_port_reset(void)
{
    s_init_result = ESP_OK;
    s_available = true;
    s_shutdown_result = ESP_OK;
    s_restart_result = ESP_OK;
    s_shutdown_calls = 0;
    s_restart_calls = 0;
}

void fake_power_port_set_init(esp_err_t error)
{
    s_init_result = error;
}

void fake_power_port_set_available(bool available)
{
    s_available = available;
}

void fake_power_port_set_shutdown_result(esp_err_t error)
{
    s_shutdown_result = error;
}

void fake_power_port_set_restart_result(esp_err_t error)
{
    s_restart_result = error;
}

size_t fake_power_port_shutdown_calls(void)
{
    return s_shutdown_calls;
}

size_t fake_power_port_restart_calls(void)
{
    return s_restart_calls;
}

esp_err_t core_power_port_init(void)
{
    return s_init_result;
}

bool core_power_port_shutdown_available(void)
{
    return s_available;
}

esp_err_t core_power_port_shutdown(void)
{
    s_shutdown_calls += 1;
    return s_shutdown_result;
}

esp_err_t core_power_port_restart(void)
{
    s_restart_calls += 1;
    return s_restart_result;
}
