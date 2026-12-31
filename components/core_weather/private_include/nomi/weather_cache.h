#ifndef NOMI_WEATHER_CACHE_H
#define NOMI_WEATHER_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/weather_internal.h"

typedef struct {
    core_weather_provider_t provider;
    double latitude;
    double longitude;
    char location_name[CORE_WEATHER_NAME_MAX];
    bool auto_location;
    int64_t fetched_at;
    int64_t observed_at;
    int64_t valid_until;
    core_weather_cond_t condition;
    int16_t provider_condition_code;
    float temperature_c;
    float temp_min_c;
    float temp_max_c;
    bool has_temp_min;
    bool has_temp_max;
    uint8_t humidity_pct;
    bool has_humidity;
    float wind_speed_kmh;
    bool has_wind_speed;
    uint16_t wind_direction_deg;
    bool has_wind_direction;
} core_weather_cache_t;

esp_err_t weather_cache_decode(const uint8_t *json, size_t len,
                               core_weather_cache_t *out);
esp_err_t weather_cache_encode(const core_weather_cache_t *cache, uint8_t *out,
                               size_t cap, size_t *out_len);
esp_err_t weather_cache_validate(const uint8_t *data, size_t len, void *ctx);

#endif
