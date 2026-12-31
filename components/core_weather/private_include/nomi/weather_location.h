#ifndef NOMI_WEATHER_LOCATION_H
#define NOMI_WEATHER_LOCATION_H

#include <stddef.h>
#include <stdint.h>

#include "nomi/weather_internal.h"

#define CORE_WEATHER_GEOIP_URL "https://ipwho.is/?lang=zh-CN"
#define CORE_WEATHER_GEOIP_RESPONSE_MAX 2048u

typedef struct {
    double latitude;
    double longitude;
    char location_name[CORE_WEATHER_NAME_MAX];
} weather_location_t;

esp_err_t weather_location_parse(const uint8_t *json, size_t len,
                                 weather_location_t *out);
esp_err_t weather_location_fetch(weather_http_get_fn_t http_get, void *http_ctx,
                                 uint8_t *response_buf, size_t response_cap,
                                 weather_location_t *out);

#endif
