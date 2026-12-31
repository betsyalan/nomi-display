#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nomi/config.h"
#include "nomi/config_internal.h"

static const char *TAG = "nomi.selfcheck";

/* Temporary 3c target bring-up check: patch the smoke test APP so the UI
   scope delivery of on_config and APP config persistence are exercised on
   the device. Not part of Core/Shell; replace with control-plane handling. */
void nomi_target_selfcheck_config_patch(void)
{
    char current[33] = {0};
    size_t len = sizeof current;
    esp_err_t error =
        core_config_get_app_string("smoke", "greeting", current, &len);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "read greeting failed: %s", esp_err_to_name(error));
        return;
    }
    if (strcmp(current, "Nomi online") == 0) {
        ESP_LOGI(TAG, "greeting already applied");
        return;
    }
    core_config_value_t value = {
        .id = "greeting", .type = CORE_CFG_TYPE_STRING, .s = "Nomi online"};
    core_config_patch_result_t result = {0};
    error = core_config_app_patch("smoke", 1, false, 0, &value, 1, &result);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "patch greeting failed: %s", esp_err_to_name(error));
        return;
    }
    ESP_LOGI(TAG, "greeting patched generation=%" PRIu32, result.generation);
}
