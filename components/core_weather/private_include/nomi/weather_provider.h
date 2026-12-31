#ifndef NOMI_WEATHER_PROVIDER_H
#define NOMI_WEATHER_PROVIDER_H

#include <stddef.h>
#include <stdint.h>

#include "nomi/net.h"
#include "nomi/weather_internal.h"

typedef esp_err_t (*core_weather_http_get_fn_t)(void *ctx,
                                                core_net_http_get_t *io);

typedef struct {
    core_weather_provider_t provider;
    weather_observation_t observation;
    char location_name[CORE_WEATHER_NAME_MAX];
} weather_provider_result_t;

esp_err_t weather_provider_fetch(weather_provider_setting_t requested,
                                 const core_weather_settings_t *settings,
                                 core_weather_http_get_fn_t http_get,
                                 void *http_ctx, uint8_t *response_buf,
                                 size_t response_cap,
                                 weather_provider_result_t *out);

esp_err_t weather_provider_build_open_meteo_url(double latitude, double longitude,
                                                char *out, size_t cap);
esp_err_t weather_provider_build_geocode_url(double latitude, double longitude,
                                              char *out, size_t cap);
esp_err_t weather_provider_build_tencent_url(const char *province,
                                              const char *city, char *out,
                                              size_t cap);

#endif
