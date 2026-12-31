#ifndef NOMI_WEATHER_PARSE_H
#define NOMI_WEATHER_PARSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/weather_internal.h"

#define CORE_WEATHER_JSON_MAX_DEPTH 8u

bool weather_json_depth_ok(const uint8_t *json, size_t len, size_t max_depth);

esp_err_t weather_parse_open_meteo(const uint8_t *json, size_t len,
                                   weather_observation_t *out);
esp_err_t weather_parse_tencent(const uint8_t *json, size_t len,
                                weather_observation_t *out);
esp_err_t weather_parse_geocode(const uint8_t *json, size_t len,
                                char *province, size_t province_cap,
                                char *city, size_t city_cap);

core_weather_cond_t weather_condition_from_wmo(int code);
core_weather_cond_t weather_condition_from_tencent(const char *description);
const char *weather_condition_to_string(core_weather_cond_t condition);
bool weather_condition_from_string(const char *text,
                                   core_weather_cond_t *out);
const char *weather_provider_to_string(core_weather_provider_t provider);
bool weather_provider_from_string(const char *text,
                                  core_weather_provider_t *out);

#endif
