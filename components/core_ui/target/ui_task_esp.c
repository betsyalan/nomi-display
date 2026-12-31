#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nomi/ui_internal.h"
#include "nomi/ui_port.h"
#include "nomi/ui_target.h"

#define UI_TASK_STACK_DEFAULT 8192u
#define UI_TASK_PRIORITY_DEFAULT 5
#define UI_TASK_CORE_DEFAULT 1
#define UI_START_TIMEOUT_MS 15000
#define UI_STATS_FIRST_DELAY_MS 5000
#define UI_STATS_PERIOD_MS 30000
#define UI_LOOP_MAX_DELAY_MS 10

static const char *TAG = "nomi.ui";
static const char *UI_TASK_NAME = "ui";

static core_ui_start_config_t s_config;
static SemaphoreHandle_t s_started;
static esp_err_t s_init_result;
static TaskHandle_t s_task;

static void log_ui_stats(TickType_t start_tick, TickType_t *last_log)
{
    TickType_t now = xTaskGetTickCount();
    if (now - start_tick < pdMS_TO_TICKS(UI_STATS_FIRST_DELAY_MS)) {
        return;
    }
    if (now - *last_log < pdMS_TO_TICKS(UI_STATS_PERIOD_MS)) {
        return;
    }
    ESP_LOGI(TAG,
             "ui stats stack_hwm=%u heap_free=%u psram_free=%u flushes=%u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL),
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)core_ui_display_flush_count());
    *last_log = now;
}

static void ui_task_main(void *arg)
{
    (void)arg;
    core_ui_port_bind_ui_task();

    lv_display_t *display = NULL;
    esp_err_t error = core_ui_display_init(&display);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "display init failed: %s", esp_err_to_name(error));
        goto fail;
    }
    error = core_ui_touch_init(display);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "touch init failed: %s", esp_err_to_name(error));
        goto fail;
    }
    ESP_LOGI(TAG, "CO5300 panel ready 466x466");
    ESP_LOGI(TAG, "CST9217 touch ready");

    if (s_config.on_thread_start != NULL) {
        s_config.on_thread_start(s_config.on_thread_start_ctx);
    }
    ESP_LOGI(TAG, "ui task started");

    bool wdt = esp_task_wdt_add(NULL) == ESP_OK;
    if (!wdt) {
        ESP_LOGW(TAG, "task watchdog subscription failed");
    }
    s_init_result = ESP_OK;
    xSemaphoreGive(s_started);

    TickType_t start_tick = xTaskGetTickCount();
    TickType_t last_log = start_tick - pdMS_TO_TICKS(UI_STATS_PERIOD_MS
                                                      - UI_STATS_FIRST_DELAY_MS);
    for (;;) {
        if (s_config.on_frame != NULL) {
            s_config.on_frame(s_config.on_frame_ctx);
        }
        uint32_t wait = lv_timer_handler();
        if (wait == LV_NO_TIMER_READY || wait == 0
            || wait > UI_LOOP_MAX_DELAY_MS) {
            wait = UI_LOOP_MAX_DELAY_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(wait));
        if (wdt) {
            esp_task_wdt_reset();
        }
        log_ui_stats(start_tick, &last_log);
    }

fail:
    s_init_result = error;
    xSemaphoreGive(s_started);
    vTaskDelete(NULL);
}

esp_err_t core_ui_start(const core_ui_start_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_task != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    s_config = *config;
    if (s_config.stack_size == 0) {
        s_config.stack_size = UI_TASK_STACK_DEFAULT;
    }
    if (s_config.priority == 0) {
        s_config.priority = UI_TASK_PRIORITY_DEFAULT;
    }
    if (s_config.core_id < 0) {
        s_config.core_id = UI_TASK_CORE_DEFAULT;
    }

    s_started = xSemaphoreCreateBinary();
    if (s_started == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_init_result = ESP_ERR_TIMEOUT;
    BaseType_t created = xTaskCreatePinnedToCore(
        ui_task_main, UI_TASK_NAME, s_config.stack_size, NULL,
        (UBaseType_t)s_config.priority, &s_task, (BaseType_t)s_config.core_id);
    if (created != pdPASS) {
        s_task = NULL;
        vSemaphoreDelete(s_started);
        s_started = NULL;
        return ESP_ERR_NO_MEM;
    }
    if (xSemaphoreTake(s_started, pdMS_TO_TICKS(UI_START_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGE(TAG, "ui task init timed out");
        return ESP_ERR_TIMEOUT;
    }
    vSemaphoreDelete(s_started);
    s_started = NULL;
    return s_init_result;
}

lv_obj_t *core_ui_root_create(void)
{
    assert(core_ui_is_ui_task());
    lv_obj_t *root = lv_obj_create(lv_screen_active());
    if (root == NULL) {
        return NULL;
    }
    const core_ui_screen_info_t *info = core_ui_screen_info();
    lv_obj_remove_style_all(root);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_size(root, info->width, info->height);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_CLICKABLE);
    return root;
}

void core_ui_root_destroy(lv_obj_t *root)
{
    assert(core_ui_is_ui_task());
    if (root != NULL) {
        lv_obj_delete(root);
    }
}
