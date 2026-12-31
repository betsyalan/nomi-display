#ifndef NOMI_WEATHER_INTERNAL_H
#define NOMI_WEATHER_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/net.h"
#include "nomi/weather.h"

#define CORE_WEATHER_RESPONSE_MAX 8192u
#define CORE_WEATHER_CACHE_MAX 8192u
#define CORE_WEATHER_HTTP_TIMEOUT_MS 8000u
#define CORE_WEATHER_SUB_MAX 8u
#define CORE_WEATHER_NAME_MAX 64u
#define CORE_WEATHER_REFRESH_MIN_MINUTES 10
#define CORE_WEATHER_REFRESH_MAX_MINUTES 180
#define CORE_WEATHER_REFRESH_DEFAULT_MINUTES 30
#define CORE_WEATHER_RETRY_1_MS (60u * 1000u)
#define CORE_WEATHER_RETRY_2_MS (5u * 60u * 1000u)
#define CORE_WEATHER_RETRY_3_MS (15u * 60u * 1000u)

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

typedef enum {
    WEATHER_LOCATION_AUTO_IP = 0,
    WEATHER_LOCATION_MANUAL,
} weather_location_mode_t;

typedef struct {
    bool enabled;
    weather_provider_setting_t provider;
    bool has_location;
    double latitude;
    double longitude;
    char location_name[CORE_WEATHER_NAME_MAX];
    int32_t refresh_minutes;
    weather_location_mode_t location_mode;
} core_weather_settings_t;

typedef void (*weather_scope_cleanup_fn_t)(void *arg);
typedef esp_err_t (*weather_http_get_fn_t)(void *ctx, core_net_http_get_t *io);

typedef struct {
    void *ctx;
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    uint64_t (*now_ms)(void *ctx);
    bool (*time_valid)(void *ctx);
    int64_t (*now_epoch)(void *ctx);
    bool (*network_ready)(void *ctx);
    weather_http_get_fn_t http_get;
    esp_err_t (*cache_load)(void *ctx, uint8_t *buf, size_t cap, size_t *out_len);
    esp_err_t (*cache_write)(void *ctx, const uint8_t *data, size_t len);
    bool (*is_ui_task)(void *ctx);
    esp_err_t (*scope_post)(void *ctx, core_ui_scope_t *scope, core_ui_cb_t cb,
                            void *arg);
    esp_err_t (*scope_cleanup_add)(void *ctx, core_ui_scope_t *scope,
                                   weather_scope_cleanup_fn_t fn, void *arg);
    esp_err_t (*scope_cleanup_remove)(void *ctx, core_ui_scope_t *scope,
                                      weather_scope_cleanup_fn_t fn, void *arg);
    esp_err_t (*scope_cancel)(void *ctx, core_ui_scope_t *scope, core_ui_cb_t cb,
                              void *arg);
} core_weather_port_t;

esp_err_t core_weather_service_init(const core_weather_port_t *port);
void core_weather_service_shutdown(void);
esp_err_t core_weather_service_start(void);
esp_err_t core_weather_service_step(void);
void core_weather_service_apply_settings(const core_weather_settings_t *settings);
void core_weather_service_get_settings(core_weather_settings_t *out);

#endif
