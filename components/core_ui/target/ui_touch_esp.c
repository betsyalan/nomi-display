#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_cst9217.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "nomi/board.h"
#include "nomi/ui_target.h"

#define TOUCH_RST GPIO_NUM_40
#define TOUCH_INT GPIO_NUM_11
#define TOUCH_I2C_HZ 400000
#define TOUCH_X_MAX 466
#define TOUCH_Y_MAX 466

static const char *TAG = "nomi.ui";
static i2c_master_bus_handle_t s_i2c;
static esp_lcd_touch_handle_t s_touch;
static lv_indev_t *s_indev;
static uint32_t s_last_activity_ms;
static bool s_pressed;

static uint32_t touch_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    if (s_touch == NULL) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    if (esp_lcd_touch_read_data(s_touch) != ESP_OK) {
        if (s_pressed) {
            s_pressed = false;
            s_last_activity_ms = touch_now_ms();
        }
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    esp_lcd_touch_point_data_t point = {0};
    uint8_t count = 0;
    if (esp_lcd_touch_get_data(s_touch, &point, &count, 1) == ESP_OK
        && count > 0) {
        data->point.x = point.x;
        data->point.y = point.y;
        data->state = LV_INDEV_STATE_PRESSED;
        s_pressed = true;
        s_last_activity_ms = touch_now_ms();
    } else {
        if (s_pressed) {
            s_last_activity_ms = touch_now_ms();
        }
        s_pressed = false;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

esp_err_t core_ui_touch_init(lv_display_t *display)
{
    if (display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(core_board_i2c_bus(&s_i2c), TAG,
                        "shared i2c bus");

    esp_lcd_panel_io_handle_t tp_io = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_config =
        ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG();
    tp_io_config.scl_speed_hz = TOUCH_I2C_HZ;
    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_io_i2c(s_i2c, &tp_io_config, &tp_io), TAG,
        "touch i2c io");

    esp_lcd_touch_config_t tp_config = {
        .x_max = TOUCH_X_MAX,
        .y_max = TOUCH_Y_MAX,
        .rst_gpio_num = TOUCH_RST,
        .int_gpio_num = TOUCH_INT,
        .levels = {.reset = 0, .interrupt = 0},
        .flags = {.swap_xy = false, .mirror_x = true, .mirror_y = true},
    };
    ESP_RETURN_ON_ERROR(
        esp_lcd_touch_new_i2c_cst9217(tp_io, &tp_config, &s_touch), TAG,
        "CST9217 init");

    s_indev = lv_indev_create();
    if (s_indev == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(s_indev, touch_read_cb);
    lv_indev_set_display(s_indev, display);
    s_pressed = false;
    s_last_activity_ms = touch_now_ms();
    return ESP_OK;
}

uint32_t core_ui_touch_last_activity_ms(void)
{
    return s_last_activity_ms;
}

bool core_ui_touch_is_pressed(void)
{
    return s_pressed;
}
