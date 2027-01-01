#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nomi/board.h"
#include "nomi/errors.h"
#include "nomi/power_port.h"

#define AXP2101_ADDR 0x34u
#define AXP2101_I2C_HZ 400000u
#define AXP2101_I2C_TIMEOUT_MS 1000
#define AXP2101_REG_CHIP_ID 0x03u
#define AXP2101_REG_COMMON_CFG 0x10u
#define AXP2101_COMMON_SW_PWROFF 0x01u

static const char *TAG = "nomi.power";
static i2c_master_dev_handle_t s_device;

static esp_err_t axp_read_reg(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(s_device, &reg, 1, value, 1,
                                       AXP2101_I2C_TIMEOUT_MS);
}

static esp_err_t axp_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t buffer[2] = {reg, value};
    return i2c_master_transmit(s_device, buffer, sizeof buffer,
                               AXP2101_I2C_TIMEOUT_MS);
}

esp_err_t core_power_port_init(void)
{
    if (s_device != NULL) {
        return ESP_OK;
    }
    i2c_master_bus_handle_t bus = NULL;
    esp_err_t error = core_board_i2c_bus(&bus);
    if (error != ESP_OK) {
        return error;
    }
    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = AXP2101_I2C_HZ,
    };
    error = i2c_master_bus_add_device(bus, &device_config, &s_device);
    if (error != ESP_OK) {
        s_device = NULL;
        ESP_LOGW(TAG, "AXP2101 add device failed: %s", esp_err_to_name(error));
        return error;
    }
    uint8_t chip_id = 0;
    error = axp_read_reg(AXP2101_REG_CHIP_ID, &chip_id);
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 probe failed: %s", esp_err_to_name(error));
        (void)i2c_master_bus_rm_device(s_device);
        s_device = NULL;
        return error;
    }
    ESP_LOGI(TAG, "AXP2101 ready");
    return ESP_OK;
}

bool core_power_port_shutdown_available(void)
{
    return s_device != NULL;
}

esp_err_t core_power_port_shutdown(void)
{
    if (s_device == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    uint8_t common_cfg = 0;
    esp_err_t error = axp_read_reg(AXP2101_REG_COMMON_CFG, &common_cfg);
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 common config read failed: %s",
                 esp_err_to_name(error));
        return error;
    }
    error = axp_write_reg(AXP2101_REG_COMMON_CFG,
                          (uint8_t)(common_cfg | AXP2101_COMMON_SW_PWROFF));
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "AXP2101 power off failed: %s", esp_err_to_name(error));
        return error;
    }
    ESP_LOGI(TAG, "AXP2101 power off requested");
    return ESP_OK;
}

esp_err_t core_power_port_restart(void)
{
    ESP_LOGI(TAG, "system restart requested");
    esp_restart();
    return ESP_FAIL;
}
