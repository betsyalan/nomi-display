#ifndef NOMI_WEATHER_INTERNAL_H
#define NOMI_WEATHER_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/weather.h"

#define CORE_WEATHER_RESPONSE_MAX 8192u
#define CORE_WEATHER_CACHE_MAX 8192u
#define CORE_WEATHER_HTTP_TIMEOUT_MS 8000u
#define CORE_WEATHER_SUB_MAX 8u
#define CORE_WEATHER_NAME_MAX 64u
#define CORE_WEATHER_REFRESH_MIN_MINUTES 10
#define CORE_WEATHER_REFRESH_MAX_MINUTES 180
#define CORE_WEATHER_REFRESH_DEFAULT_MINUTES 30

typedef enum {
    WEATHER_PROVIDER_AUTO = 0,
    WEATHER_PROVIDER_TENCENT,
    WEATHER_PROVIDER_OPEN_METEO,
} weather_provider_setting_t;

typedef struct {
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
    int64_t observed_at;
} weather_observation_t;

typedef struct {
    bool enabled;
    weather_provider_setting_t provider;
    bool has_location;
    double latitude;
    double longitude;
    char location_name[CORE_WEATHER_NAME_MAX];
    int32_t refresh_minutes;
} core_weather_settings_t;

#endif
