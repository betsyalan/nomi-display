#include <stdbool.h>
#include <stddef.h>

#include "nomi/config_internal.h"
#include "nomi/time_config.h"
#include "nomi/time_internal.h"

static bool s_bound;

static void time_config_apply(void)
{
    char timezone[32] = {0};
    size_t length = sizeof timezone;
    if (core_config_get_core_enum("timezone", timezone, &length) == ESP_OK) {
        core_time_service_set_timezone(timezone);
    }
}

static void time_config_listener(const char *app_id, void *ctx)
{
    (void)ctx;
    if (app_id != NULL) {
        return;
    }
    time_config_apply();
}

esp_err_t core_time_config_bind(void)
{
    if (s_bound) {
        return ESP_OK;
    }
    char timezone[32] = {0};
    size_t length = sizeof timezone;
    esp_err_t error =
        core_config_get_core_enum("timezone", timezone, &length);
    if (error != ESP_OK) {
        return error;
    }
    core_time_service_set_timezone(timezone);
    error = core_config_add_listener(time_config_listener, NULL);
    if (error != ESP_OK) {
        return error;
    }
    s_bound = true;
    return ESP_OK;
}

void core_time_config_unbind(void)
{
    if (!s_bound) {
        return;
    }
    (void)core_config_remove_listener(time_config_listener, NULL);
    s_bound = false;
}
