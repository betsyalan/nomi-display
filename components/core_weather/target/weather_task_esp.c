#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nomi/net.h"
#include "nomi/storage_internal.h"
#include "nomi/time.h"
#include "nomi/ui_internal.h"
#include "nomi/weather_cache.h"
#include "nomi/weather_config.h"
#include "nomi/weather_internal.h"
#include "nomi/weather_target.h"

#define WEATHER_TAG "nomi.weather"
#define WEATHER_TASK_STACK 8192u
#define WEATHER_TASK_PRIORITY 3
#define WEATHER_TASK_CORE 0
#define WEATHER_LOOP_MS 1000u
#define WEATHER_STATS_FIRST_DELAY_MS 5000
#define WEATHER_STATS_PERIOD_MS 30000

static void weather_wdt_reset(void)
{
    if (esp_task_wdt_status(NULL) == ESP_OK) {
        (void)esp_task_wdt_reset();
    }
}

static portMUX_TYPE s_weather_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_started;
static TaskHandle_t s_task;

static void weather_lock(void *ctx)
{
    (void)ctx;
    portENTER_CRITICAL(&s_weather_lock);
}

static void weather_unlock(void *ctx)
{
    (void)ctx;
    portEXIT_CRITICAL(&s_weather_lock);
}

static uint64_t weather_now_ms(void *ctx)
{
    (void)ctx;
    return (uint64_t)(esp_timer_get_time() / 1000);
}

static bool weather_time_valid(void *ctx)
{
    (void)ctx;
    core_time_status_t status = {0};
    return core_time_get_status(&status) == ESP_OK && status.time_valid;
}

static int64_t weather_now_epoch(void *ctx)
{
    (void)ctx;
    return (int64_t)time(NULL);
}

static bool weather_network_ready(void *ctx)
{
    (void)ctx;
    core_net_status_t status = {0};
    return core_net_get_status(&status) == ESP_OK
           && status.state == CORE_NET_WIFI_GOT_IP && status.ip_ready;
}

static esp_err_t weather_cache_load(void *ctx, uint8_t *buf, size_t cap,
                                    size_t *out_len)
{
    (void)ctx;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    weather_wdt_reset();
    esp_err_t error = core_storage_weather_cache_load(weather_cache_validate,
                                                      NULL, buf, cap, out_len,
                                                      &source);
    weather_wdt_reset();
    return error;
}

static esp_err_t weather_cache_write(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    weather_wdt_reset();
    esp_err_t error = core_storage_weather_cache_write(data, len,
                                                       weather_cache_validate,
                                                       NULL);
    weather_wdt_reset();
    return error;
}

static esp_err_t weather_http_get(void *ctx, core_net_http_get_t *io)
{
    (void)ctx;
    weather_wdt_reset();
    esp_err_t error = core_net_http_get(io);
    weather_wdt_reset();
    return error;
}

static bool weather_is_ui_task(void *ctx)
{
    (void)ctx;
    return core_ui_is_ui_task();
}

static esp_err_t weather_scope_post(void *ctx, core_ui_scope_t *scope,
                                    core_ui_cb_t cb, void *arg)
{
    (void)ctx;
    return core_ui_scope_post(scope, cb, arg);
}

static esp_err_t weather_scope_cleanup_add(void *ctx, core_ui_scope_t *scope,
                                           weather_scope_cleanup_fn_t fn,
                                           void *arg)
{
    (void)ctx;
    return core_ui_scope_add_cleanup(scope, fn, arg);
}

static esp_err_t weather_scope_cleanup_remove(void *ctx, core_ui_scope_t *scope,
                                              weather_scope_cleanup_fn_t fn,
                                              void *arg)
{
    (void)ctx;
    return core_ui_scope_remove_cleanup(scope, fn, arg);
}

static esp_err_t weather_scope_cancel(void *ctx, core_ui_scope_t *scope,
                                      core_ui_cb_t cb, void *arg)
{
    (void)ctx;
    return core_ui_scope_cancel(scope, cb, arg);
}

static void log_weather_stats(TickType_t start_tick, TickType_t *last_log)
{
    TickType_t now = xTaskGetTickCount();
    if (now - start_tick < pdMS_TO_TICKS(WEATHER_STATS_FIRST_DELAY_MS)) {
        return;
    }
    if (now - *last_log < pdMS_TO_TICKS(WEATHER_STATS_PERIOD_MS)) {
        return;
    }
    ESP_LOGI(WEATHER_TAG,
             "weather stats stack_hwm=%u heap_free=%u psram_free=%u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL),
             (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    *last_log = now;
}

static void weather_task_main(void *arg)
{
    (void)arg;
    bool wdt = esp_task_wdt_add(NULL) == ESP_OK;
    if (!wdt) {
        ESP_LOGW(WEATHER_TAG, "task watchdog subscription failed");
    }
    TickType_t start_tick = xTaskGetTickCount();
    TickType_t last_log = start_tick
                          - pdMS_TO_TICKS(WEATHER_STATS_PERIOD_MS
                                          - WEATHER_STATS_FIRST_DELAY_MS);
    while (true) {
        if (wdt) {
            weather_wdt_reset();
        }
        (void)core_weather_service_step();
        if (wdt) {
            weather_wdt_reset();
        }
        vTaskDelay(pdMS_TO_TICKS(WEATHER_LOOP_MS));
        log_weather_stats(start_tick, &last_log);
    }
}

esp_err_t core_weather_target_start(void)
{
    if (s_started) {
        return ESP_OK;
    }
    core_weather_port_t port = {
        .ctx = NULL,
        .lock = weather_lock,
        .unlock = weather_unlock,
        .now_ms = weather_now_ms,
        .time_valid = weather_time_valid,
        .now_epoch = weather_now_epoch,
        .network_ready = weather_network_ready,
        .http_get = weather_http_get,
        .cache_load = weather_cache_load,
        .cache_write = weather_cache_write,
        .is_ui_task = weather_is_ui_task,
        .scope_post = weather_scope_post,
        .scope_cleanup_add = weather_scope_cleanup_add,
        .scope_cleanup_remove = weather_scope_cleanup_remove,
        .scope_cancel = weather_scope_cancel,
    };
    esp_err_t error = core_weather_service_init(&port);
    if (error != ESP_OK) {
        return error;
    }
    error = core_weather_config_bind();
    if (error != ESP_OK) {
        core_weather_service_shutdown();
        return error;
    }
    error = core_weather_service_start();
    if (error != ESP_OK) {
        core_weather_config_unbind();
        core_weather_service_shutdown();
        return error;
    }
    if (xTaskCreatePinnedToCore(weather_task_main, "weather",
                                WEATHER_TASK_STACK, NULL,
                                WEATHER_TASK_PRIORITY, &s_task,
                                WEATHER_TASK_CORE) != pdPASS) {
        core_weather_config_unbind();
        core_weather_service_shutdown();
        return ESP_ERR_NO_MEM;
    }
    s_started = true;
    ESP_LOGI(WEATHER_TAG, "started");
    return ESP_OK;
}
