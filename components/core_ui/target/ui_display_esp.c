#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lvgl.h"
#include "nomi/errors.h"
#include "nomi/ui_target.h"

#define LCD_H_RES 466
#define LCD_V_RES 466
#define LCD_PIXELS ((size_t)LCD_H_RES * (size_t)LCD_V_RES)
#define LCD_CS GPIO_NUM_12
#define LCD_PCLK GPIO_NUM_38
#define LCD_D0 GPIO_NUM_4
#define LCD_D1 GPIO_NUM_5
#define LCD_D2 GPIO_NUM_6
#define LCD_D3 GPIO_NUM_7
#define LCD_RST GPIO_NUM_39
#define LCD_SPI_HOST SPI2_HOST
#define LCD_PCLK_HZ (40 * 1000 * 1000)
#define LCD_TILE_LINES 12
#define LCD_DMA_TIMEOUT_MS 200

static const char *TAG = "nomi.ui";

/* Waveshare ESP32-S3-Touch-AMOLED-1.75 CO5300 panel initialization. The
   0x2A/0x2B windows include the 6-pixel column offset. */
static const co5300_lcd_init_cmd_t s_init_cmds[] = {
    {0xFE, (const uint8_t[]){0x20}, 1, 0},
    {0x19, (const uint8_t[]){0x10}, 1, 0},
    {0x1C, (const uint8_t[]){0xA0}, 1, 0},
    {0xFE, (const uint8_t[]){0x00}, 1, 0},
    {0xC4, (const uint8_t[]){0x80}, 1, 0},
    {0x3A, (const uint8_t[]){0x55}, 1, 0},
    {0x35, (const uint8_t[]){0x00}, 1, 0},
    {0x53, (const uint8_t[]){0x20}, 1, 0},
    {0x51, (const uint8_t[]){0xFF}, 1, 0},
    {0x63, (const uint8_t[]){0xFF}, 1, 0},
    {0x2A, (const uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0},
    {0x2B, (const uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 600},
    {0x11, NULL, 0, 600},
    {0x29, NULL, 0, 0},
};

typedef struct {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    lv_display_t *display;
    uint16_t *framebuffer;
    uint16_t *dma_tile;
    SemaphoreHandle_t dma_done;
    uint8_t brightness;
    bool powered;
} display_state_t;

static display_state_t s_display;
static uint32_t s_flush_count;

static uint32_t display_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool IRAM_ATTR display_color_done(esp_lcd_panel_io_handle_t io,
                                         esp_lcd_panel_io_event_data_t *event,
                                         void *user_ctx)
{
    (void)io;
    (void)event;
    BaseType_t woken = pdFALSE;
    SemaphoreHandle_t done = (SemaphoreHandle_t)user_ctx;
    if (done != NULL) {
        xSemaphoreGiveFromISR(done, &woken);
    }
    return woken == pdTRUE;
}

static void display_flush_cb(lv_display_t *disp, const lv_area_t *area,
                             uint8_t *px_map)
{
    (void)area;
    (void)px_map;
    if (!s_display.powered) {
        lv_display_flush_ready(disp);
        return;
    }
    for (int y = 0; y < LCD_V_RES; y += LCD_TILE_LINES) {
        int lines = LCD_V_RES - y;
        if (lines > LCD_TILE_LINES) {
            lines = LCD_TILE_LINES;
        }
        /* CO5300 QSPI expects RGB565 pixels in wire (big-endian) byte order.
           LVGL renders native little-endian RGB565, so swap each pixel while
           staging the DMA tile. Without this, white/black look fine but every
           anti-aliased grey edge becomes colored speckle noise. */
        const uint16_t *source =
            s_display.framebuffer + (size_t)y * LCD_H_RES;
        size_t pixels = (size_t)LCD_H_RES * (size_t)lines;
        for (size_t i = 0; i < pixels; ++i) {
            s_display.dma_tile[i] = __builtin_bswap16(source[i]);
        }
        (void)xSemaphoreTake(s_display.dma_done, 0);
        esp_err_t err = esp_lcd_panel_draw_bitmap(
            s_display.panel, 0, y, LCD_H_RES, y + lines, s_display.dma_tile);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "CO5300 draw failed: %s", esp_err_to_name(err));
            break;
        }
        if (xSemaphoreTake(s_display.dma_done,
                           pdMS_TO_TICKS(LCD_DMA_TIMEOUT_MS)) != pdTRUE) {
            ESP_LOGE(TAG, "CO5300 dma timeout at y=%d", y);
            break;
        }
    }
    s_flush_count += 1;
    lv_display_flush_ready(disp);
}

esp_err_t core_ui_display_init(lv_display_t **out_display)
{
    if (out_display == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_display = NULL;

    s_display.dma_done = xSemaphoreCreateBinary();
    if (s_display.dma_done == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_display.framebuffer = heap_caps_calloc(
        LCD_PIXELS, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_display.dma_tile = heap_caps_malloc(
        (size_t)LCD_H_RES * LCD_TILE_LINES * sizeof(uint16_t),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (s_display.framebuffer == NULL || s_display.dma_tile == NULL) {
        ESP_LOGE(TAG, "display buffers unavailable (psram/heap)");
        return ESP_ERR_NO_MEM;
    }

    spi_bus_config_t buscfg = CO5300_PANEL_BUS_QSPI_CONFIG(
        LCD_PCLK, LCD_D0, LCD_D1, LCD_D2, LCD_D3,
        LCD_PIXELS * sizeof(uint16_t));
    ESP_RETURN_ON_ERROR(
        spi_bus_initialize(LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG,
        "QSPI bus init");

    esp_lcd_panel_io_spi_config_t io_config = CO5300_PANEL_IO_QSPI_CONFIG(
        LCD_CS, display_color_done, s_display.dma_done);
    io_config.pclk_hz = LCD_PCLK_HZ;
    io_config.trans_queue_depth = 10;
    co5300_vendor_config_t vendor_config = {
        .init_cmds = s_init_cmds,
        .init_cmds_size = sizeof(s_init_cmds) / sizeof(s_init_cmds[0]),
        .flags = {.use_qspi_interface = 1},
    };
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_config,
    };
    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST,
                                 &io_config, &s_display.io),
        TAG, "panel io init");
    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_co5300(s_display.io, &panel_config, &s_display.panel),
        TAG, "CO5300 panel init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(s_display.panel, 0x06, 0), TAG,
                        "panel gap");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_display.panel), TAG,
                        "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_display.panel), TAG,
                        "panel init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_display.panel, true), TAG,
                        "panel on");
    ESP_RETURN_ON_ERROR(
        esp_lcd_panel_co5300_set_brightness(s_display.panel, 100), TAG,
        "panel brightness");
    s_display.brightness = 100;
    s_display.powered = true;

    lv_init();
    lv_tick_set_cb(display_tick_ms);
    lv_display_t *disp = lv_display_create(LCD_H_RES, LCD_V_RES);
    if (disp == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, s_display.framebuffer, NULL,
                           (uint32_t)(LCD_PIXELS * sizeof(uint16_t)),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, display_flush_cb);
    s_display.display = disp;
    *out_display = disp;
    return ESP_OK;
}

uint32_t core_ui_display_flush_count(void)
{
    return s_flush_count;
}

esp_err_t core_ui_display_set_brightness(uint8_t percent)
{
    if (percent > 100) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (s_display.panel == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    esp_err_t error =
        esp_lcd_panel_co5300_set_brightness(s_display.panel, percent);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "brightness set failed: %s", esp_err_to_name(error));
        return error;
    }
    s_display.brightness = percent;
    return ESP_OK;
}

uint8_t core_ui_display_brightness(void)
{
    return s_display.brightness;
}

esp_err_t core_ui_display_set_powered(bool on)
{
    if (s_display.panel == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (s_display.powered == on) {
        return ESP_OK;
    }
    if (!on) {
        esp_err_t error = esp_lcd_panel_disp_on_off(s_display.panel, false);
        if (error != ESP_OK) {
            ESP_LOGE(TAG, "display off failed: %s", esp_err_to_name(error));
            return error;
        }
        s_display.powered = false;
        ESP_LOGI(TAG, "display off");
        return ESP_OK;
    }
    esp_err_t error = esp_lcd_panel_disp_on_off(s_display.panel, true);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "display on failed: %s", esp_err_to_name(error));
        return error;
    }
    error =
        esp_lcd_panel_co5300_set_brightness(s_display.panel, s_display.brightness);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "display brightness restore failed: %s",
                 esp_err_to_name(error));
        (void)esp_lcd_panel_disp_on_off(s_display.panel, false);
        return error;
    }
    s_display.powered = true;
    lv_obj_t *screen = lv_screen_active();
    if (screen != NULL) {
        lv_obj_invalidate(screen);
    }
    ESP_LOGI(TAG, "display on");
    return ESP_OK;
}

bool core_ui_display_is_powered(void)
{
    return s_display.powered;
}
