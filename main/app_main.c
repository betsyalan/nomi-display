#include <inttypes.h>
#include <stdbool.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nomi/app_shell.h"
#include "nomi/config_internal.h"
#include "nomi/errors.h"
#include "nomi/storage_target.h"
#include "nomi/net_target.h"
#include "nomi/power.h"
#include "nomi/time_target.h"
#include "nomi/weather_target.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"

#include "app_registry.h"

static const char *TAG = "nomi.target";
static uint8_t storage_work_buf[CORE_STORAGE_APP_FILE_MAX];
static esp_err_t s_shell_error;

static void target_network_ready(bool ready, void *ctx)
{
    (void)ctx;
    core_time_target_set_network_ready(ready);
}

static bool target_app_registered(const char *app_id, void *ctx)
{
    (void)ctx;
    return app_registry_contains(app_id);
}

static void target_shell_start(void *arg)
{
    (void)arg;
    app_shell_config_t config = {
        .descriptors = g_app_registry,
        .descriptor_count = g_app_registry_count,
    };
    esp_err_t error = app_shell_configure(&config);
    if (error == ESP_OK) {
        error = app_shell_start();
    }
    if (error != ESP_OK) {
        s_shell_error = error;
        ESP_LOGE(TAG, "shell start failed: %s", esp_err_to_name(error));
        return;
    }
    const app_descriptor_t *active = app_shell_active();
    if (active != NULL) {
        ESP_LOGI(TAG, "shell ready active=%s (restored current)", active->id);
        return;
    }
    if (app_shell_visible_count() > 0) {
        const app_descriptor_t *first = app_shell_visible_get(0);
        if (first != NULL) {
            ESP_LOGI(TAG,
                     "shell ready active=(launcher); bring-up activate first "
                     "visible id=%s",
                     first->id);
            error = app_shell_activate(first->id);
            if (error != ESP_OK) {
                s_shell_error = error;
                ESP_LOGE(TAG, "bring-up activate failed: %s",
                         esp_err_to_name(error));
                return;
            }
        }
    }
    active = app_shell_active();
    ESP_LOGI(TAG, "shell ready active=%s",
             active != NULL ? active->id : "(none)");
}

static void target_shell_frame(void *arg)
{
    (void)arg;
    esp_err_t error = app_shell_process_ui();
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "shell ui processing failed: %s",
                 esp_err_to_name(error));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "NOMI target boot: core_common=%d", (int)ESP_OK);
    ESP_ERROR_CHECK(core_storage_target_nvs_init());
    ESP_ERROR_CHECK(core_storage_target_data_mount());
    core_storage_config_t storage = {
        .backend = core_storage_target_file_backend(),
        .work_buf = storage_work_buf,
        .work_buf_size = sizeof storage_work_buf,
        .app_registered = target_app_registered,
    };
    ESP_ERROR_CHECK(core_storage_configure(&storage));
    core_config_config_t config = {.nvs = core_storage_target_nvs_backend()};
    ESP_ERROR_CHECK(core_config_configure(&config));
    uint32_t generation = 0;
    ESP_ERROR_CHECK(core_config_get_core_generation(&generation));
    ESP_LOGI(TAG, "NOMI target config generation=%" PRIu32, generation);
    ESP_LOGI(TAG, "NOMI target app registry count=%u",
             (unsigned)g_app_registry_count);
    esp_err_t time_error = core_time_target_start();
    if (time_error != ESP_OK) {
        ESP_LOGW(TAG, "core time start failed: %s",
                 esp_err_to_name(time_error));
    }
    esp_err_t net_error = core_net_target_start(target_network_ready, NULL);
    if (net_error != ESP_OK) {
        ESP_LOGW(TAG, "core net start failed: %s",
                 esp_err_to_name(net_error));
    }
    esp_err_t weather_error = core_weather_target_start();
    if (weather_error != ESP_OK) {
        ESP_LOGW(TAG, "core weather start failed: %s",
                 esp_err_to_name(weather_error));
    }
    esp_err_t power_error = core_power_init();
    if (power_error != ESP_OK) {
        ESP_LOGW(TAG, "core power init failed: %s",
                 esp_err_to_name(power_error));
    }

    core_ui_start_config_t ui_config = {
        .stack_size = 8192,
        .priority = 5,
        .core_id = 1,
        .on_thread_start = target_shell_start,
        .on_thread_start_ctx = NULL,
        .on_frame = target_shell_frame,
        .on_frame_ctx = NULL,
    };
    esp_err_t error = core_ui_start(&ui_config);
    if (error != ESP_OK || s_shell_error != ESP_OK) {
        ESP_LOGE(TAG, "NOMI target fatal init: ui=%s shell=%s",
                 esp_err_to_name(error), esp_err_to_name(s_shell_error));
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
        return;
    }
    ESP_LOGI(TAG, "NOMI target ready");
}
