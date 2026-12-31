#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nomi/config_internal.h"
#include "nomi/weather_config.h"
#include "nomi/weather_internal.h"

static bool s_bound;

static void copy_name(char *dst, size_t cap, const char *src)
{
    if (dst == NULL || cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= cap) {
        len = cap - 1;
        while (len > 0 && ((unsigned char)src[len] & 0xC0u) == 0x80u) {
            len -= 1;
        }
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static esp_err_t load_settings(core_weather_settings_t *settings)
{
    memset(settings, 0, sizeof *settings);
    settings->enabled = true;
    settings->provider = WEATHER_PROVIDER_AUTO;
    settings->refresh_minutes = CORE_WEATHER_REFRESH_DEFAULT_MINUTES;
    settings->location_mode = WEATHER_LOCATION_AUTO_IP;

    bool enabled = true;
    esp_err_t error = core_config_get_core_bool("weather_enabled", &enabled);
    if (error == ESP_ERR_NOMI_NOT_READY) {
        return error;
    }
    if (error == ESP_OK) {
        settings->enabled = enabled;
    }

    char provider[32] = {0};
    size_t provider_len = sizeof provider;
    error = core_config_get_core_enum("weather_provider", provider, &provider_len);
    if (error == ESP_ERR_NOMI_NOT_READY) {
        return error;
    }
    if (error == ESP_OK) {
        if (strcmp(provider, "tencent") == 0) {
            settings->provider = WEATHER_PROVIDER_TENCENT;
        } else if (strcmp(provider, "open_meteo") == 0) {
            settings->provider = WEATHER_PROVIDER_OPEN_METEO;
        }
    }

    char location_mode[16] = {0};
    size_t location_mode_len = sizeof location_mode;
    error = core_config_get_core_enum("weather_location_mode", location_mode,
                                      &location_mode_len);
    if (error == ESP_ERR_NOMI_NOT_READY) {
        return error;
    }
    if (error == ESP_OK && strcmp(location_mode, "manual") == 0) {
        settings->location_mode = WEATHER_LOCATION_MANUAL;
    }

    double latitude = 0;
    double longitude = 0;
    esp_err_t lat_error = core_config_get_core_number("weather_latitude", &latitude);
    if (lat_error == ESP_ERR_NOMI_NOT_READY) {
        return lat_error;
    }
    esp_err_t lon_error = core_config_get_core_number("weather_longitude", &longitude);
    if (lon_error == ESP_ERR_NOMI_NOT_READY) {
        return lon_error;
    }
    if (lat_error == ESP_OK && lon_error == ESP_OK && isfinite(latitude)
        && isfinite(longitude) && latitude >= -90.0 && latitude <= 90.0
        && longitude >= -180.0 && longitude <= 180.0) {
        settings->has_location = true;
        settings->latitude = latitude;
        settings->longitude = longitude;
    }

    char name[CORE_WEATHER_NAME_MAX + 1] = {0};
    size_t name_len = sizeof name;
    error = core_config_get_core_string("weather_location_name", name, &name_len);
    if (error == ESP_ERR_NOMI_NOT_READY) {
        return error;
    }
    if (error == ESP_OK) {
        copy_name(settings->location_name, sizeof settings->location_name, name);
    }

    int32_t refresh = CORE_WEATHER_REFRESH_DEFAULT_MINUTES;
    error = core_config_get_core_int("weather_refresh_minutes", &refresh);
    if (error == ESP_ERR_NOMI_NOT_READY) {
        return error;
    }
    if (error == ESP_OK && refresh >= CORE_WEATHER_REFRESH_MIN_MINUTES
        && refresh <= CORE_WEATHER_REFRESH_MAX_MINUTES) {
        settings->refresh_minutes = refresh;
    }
    return ESP_OK;
}

static void weather_config_listener(const char *app_id, void *ctx)
{
    (void)ctx;
    if (app_id != NULL) {
        return;
    }
    core_weather_settings_t settings;
    if (load_settings(&settings) == ESP_OK) {
        core_weather_service_apply_settings(&settings);
    }
}

esp_err_t core_weather_config_bind(void)
{
    if (s_bound) {
        return ESP_OK;
    }
    core_weather_settings_t settings;
    esp_err_t error = load_settings(&settings);
    if (error != ESP_OK) {
        return error;
    }
    core_weather_service_apply_settings(&settings);
    error = core_config_add_listener(weather_config_listener, NULL);
    if (error != ESP_OK) {
        return error;
    }
    s_bound = true;
    return ESP_OK;
}

void core_weather_config_unbind(void)
{
    if (!s_bound) {
        return;
    }
    (void)core_config_remove_listener(weather_config_listener, NULL);
    s_bound = false;
}
