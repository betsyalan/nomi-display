#include <stdbool.h>
#include <stddef.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "nomi/board.h"

#define BOARD_I2C_PORT I2C_NUM_1
#define BOARD_I2C_SCL GPIO_NUM_14
#define BOARD_I2C_SDA GPIO_NUM_15

static const char *TAG = "nomi.board";
static i2c_master_bus_handle_t s_bus;
static bool s_init_attempted;
static esp_err_t s_init_result = ESP_ERR_INVALID_STATE;

esp_err_t core_board_i2c_bus(i2c_master_bus_handle_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out = NULL;
    if (!s_init_attempted) {
        /* First use is in the target init sequence (core_power_init before
           core_ui_start) or from core_ui touch init; no second owner is
           allowed to create a bus on the same pins. */
        s_init_attempted = true;
        i2c_master_bus_config_t bus_config = {
            .i2c_port = BOARD_I2C_PORT,
            .sda_io_num = BOARD_I2C_SDA,
            .scl_io_num = BOARD_I2C_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags = {.enable_internal_pullup = true},
        };
        s_init_result = i2c_new_master_bus(&bus_config, &s_bus);
        if (s_init_result != ESP_OK) {
            s_bus = NULL;
            ESP_LOGE(TAG, "shared i2c bus init failed: %s",
                     esp_err_to_name(s_init_result));
        } else {
            ESP_LOGI(TAG, "shared i2c bus ready");
        }
    }
    if (s_init_result != ESP_OK) {
        return s_init_result;
    }
    *out = s_bus;
    return ESP_OK;
}
