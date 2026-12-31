#ifndef NOMI_WEATHER_H
#define NOMI_WEATHER_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"
#include "nomi/ui.h"

typedef enum {
    CORE_WEATHER_COND_UNKNOWN = 0,
    CORE_WEATHER_COND_CLEAR,
    CORE_WEATHER_COND_PARTLY_CLOUDY,
    CORE_WEATHER_COND_CLOUDY,
    CORE_WEATHER_COND_OVERCAST,
    CORE_WEATHER_COND_RAIN,
    CORE_WEATHER_COND_SHOWER,
    CORE_WEATHER_COND_SNOW,
    CORE_WEATHER_COND_SLEET,
    CORE_WEATHER_COND_FOG,
    CORE_WEATHER_COND_HAZE,
    CORE_WEATHER_COND_WINDY,
    CORE_WEATHER_COND_THUNDERSTORM,
} core_weather_cond_t;

typedef enum {
    CORE_WEATHER_PROVIDER_NONE = 0,
    CORE_WEATHER_PROVIDER_TENCENT,
    CORE_WEATHER_PROVIDER_OPEN_METEO,
} core_weather_provider_t;

typedef enum {
    CORE_WEATHER_ERROR_NONE = 0,
    CORE_WEATHER_ERROR_LOCATION_UNSET,
    CORE_WEATHER_ERROR_WAITING_NETWORK,
    CORE_WEATHER_ERROR_WAITING_TIME,
    CORE_WEATHER_ERROR_PROVIDER,
    CORE_WEATHER_ERROR_PARSE,
    CORE_WEATHER_ERROR_STORAGE,
    CORE_WEATHER_ERROR_TIMEOUT,
    CORE_WEATHER_ERROR_UNSUPPORTED,
    CORE_WEATHER_ERROR_LOCATION_FAILED,
} core_weather_error_t;

typedef struct {
    bool available;
    bool fresh;
    bool fetching;
    core_weather_provider_t provider;
    int64_t fetched_at;
    int64_t observed_at;
    int64_t valid_until;
    core_weather_error_t last_error;
    core_weather_cond_t condition;
    int16_t provider_condition_code;
    float temperature_c;
    float temp_min_c;
    float temp_max_c;
    uint8_t humidity_pct;
    float wind_speed_kmh;
    uint16_t wind_direction_deg;
    char location_name[64];
    bool has_humidity;
    bool has_wind_speed;
} core_weather_snapshot_t;

/* Caller-provided subscription storage. The fields are private to core_weather. */
struct core_weather_sub {
    void *node;
    uint32_t token;
};
typedef struct core_weather_sub core_weather_sub_t;

typedef void (*core_weather_cb_t)(const core_weather_snapshot_t *snapshot,
                                  void *user_ctx);

esp_err_t core_weather_get_snapshot(core_weather_snapshot_t *out);
esp_err_t core_weather_request_refresh(void);
esp_err_t core_weather_subscribe(core_ui_scope_t *scope, core_weather_cb_t cb,
                                 void *user_ctx, core_weather_sub_t *sub);
esp_err_t core_weather_unsubscribe(core_weather_sub_t *sub);

#endif
