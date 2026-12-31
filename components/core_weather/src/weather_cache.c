#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "nomi/weather_cache.h"
#include "nomi/weather_parse.h"

#define WEATHER_CACHE_TIMESTAMP_MAX 253402300799LL

static const cJSON *member(const cJSON *object, const char *key)
{
    if (!cJSON_IsObject(object)) {
        return NULL;
    }
    return cJSON_GetObjectItemCaseSensitive(object, key);
}

static bool number_value(const cJSON *object, const char *key, double *out)
{
    const cJSON *item = member(object, key);
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)) {
        return false;
    }
    *out = item->valuedouble;
    return true;
}

static bool optional_number(const cJSON *object, const char *key,
                            bool *present, double *out)
{
    const cJSON *item = member(object, key);
    if (item == NULL || cJSON_IsNull(item)) {
        *present = false;
        return true;
    }
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)) {
        return false;
    }
    *present = true;
    *out = item->valuedouble;
    return true;
}

static bool integer_value(const cJSON *object, const char *key, int64_t min,
                          int64_t max, int64_t *out)
{
    double value = 0;
    if (!number_value(object, key, &value) || value != floor(value)
        || value < (double)min || value > (double)max) {
        return false;
    }
    *out = (int64_t)value;
    return true;
}

static bool optional_integer(const cJSON *object, const char *key, int64_t min,
                             int64_t max, bool *present, int64_t *out)
{
    const cJSON *item = member(object, key);
    if (item == NULL || cJSON_IsNull(item)) {
        *present = false;
        return true;
    }
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)
        || item->valuedouble != floor(item->valuedouble)
        || item->valuedouble < (double)min || item->valuedouble > (double)max) {
        return false;
    }
    *present = true;
    *out = (int64_t)item->valuedouble;
    return true;
}

static bool string_value(const cJSON *object, const char *key,
                         const char **out)
{
    const cJSON *item = member(object, key);
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }
    *out = item->valuestring;
    return true;
}

static bool optional_string(const cJSON *object, const char *key,
                            const char **out)
{
    const cJSON *item = member(object, key);
    if (item == NULL || cJSON_IsNull(item)) {
        *out = "";
        return true;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }
    *out = item->valuestring;
    return true;
}

static bool temp_valid(double value)
{
    return isfinite(value) && value >= -100.0 && value <= 100.0;
}

static bool coordinate_valid(double latitude, double longitude)
{
    return isfinite(latitude) && isfinite(longitude) && latitude >= -90.0
           && latitude <= 90.0 && longitude >= -180.0 && longitude <= 180.0;
}

esp_err_t weather_cache_decode(const uint8_t *json, size_t len,
                               core_weather_cache_t *out)
{
    if (json == NULL || len == 0 || len > CORE_WEATHER_CACHE_MAX
        || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!weather_json_depth_ok(json, len, CORE_WEATHER_JSON_MAX_DEPTH)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memset(out, 0, sizeof *out);
    cJSON *root = cJSON_ParseWithLength((const char *)json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    bool ok = false;
    const char *format = NULL;
    int64_t version = 0;
    if (string_value(root, "format", &format)
        && strcmp(format, "nomi.weather-cache") == 0
        && integer_value(root, "format_version", 1, 1, &version)) {
        ok = true;
    }
    const char *provider_text = NULL;
    core_weather_provider_t provider = CORE_WEATHER_PROVIDER_NONE;
    if (!ok || !string_value(root, "provider", &provider_text)
        || !weather_provider_from_string(provider_text, &provider)
        || provider == CORE_WEATHER_PROVIDER_NONE) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->provider = provider;
    const cJSON *location = member(root, "location");
    if (!cJSON_IsObject(location)
        || !number_value(location, "latitude", &out->latitude)
        || !number_value(location, "longitude", &out->longitude)
        || !coordinate_valid(out->latitude, out->longitude)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const char *name = NULL;
    if (!optional_string(location, "name", &name)
        || strlen(name) > CORE_WEATHER_NAME_MAX - 1u) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    (void)snprintf(out->location_name, sizeof out->location_name, "%s", name);
    const cJSON *auto_item = member(root, "auto_location");
    if (auto_item != NULL) {
        if (!cJSON_IsBool(auto_item)) {
            cJSON_Delete(root);
            return ESP_ERR_NOMI_VALIDATION;
        }
        out->auto_location = cJSON_IsTrue(auto_item);
    }
    if (!integer_value(root, "fetched_at", 0, WEATHER_CACHE_TIMESTAMP_MAX,
                       &out->fetched_at)
        || !integer_value(root, "valid_until", 0, WEATHER_CACHE_TIMESTAMP_MAX,
                          &out->valid_until)
        || out->valid_until < out->fetched_at) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    bool observed_present = false;
    int64_t observed = 0;
    if (!optional_integer(root, "observed_at", 0, WEATHER_CACHE_TIMESTAMP_MAX,
                          &observed_present, &observed)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->observed_at = observed_present ? observed : 0;
    const char *condition_text = NULL;
    if (!string_value(root, "condition", &condition_text)
        || !weather_condition_from_string(condition_text, &out->condition)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    int64_t code = 0;
    if (!integer_value(root, "provider_condition_code", -1, 32767, &code)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->provider_condition_code = (int16_t)code;
    double value = 0;
    if (!number_value(root, "temperature_c", &value) || !temp_valid(value)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->temperature_c = (float)value;
    bool present = false;
    int64_t integer = 0;
    if (!optional_number(root, "temp_min_c", &present, &value)
        || (present && !temp_valid(value))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->has_temp_min = present;
    out->temp_min_c = present ? (float)value : NAN;
    if (!optional_number(root, "temp_max_c", &present, &value)
        || (present && !temp_valid(value))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->has_temp_max = present;
    out->temp_max_c = present ? (float)value : NAN;
    if (!optional_integer(root, "humidity_pct", 0, 100, &present, &integer)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->has_humidity = present;
    out->humidity_pct = present ? (uint8_t)integer : 0;
    if (!optional_number(root, "wind_speed_kmh", &present, &value)
        || (present && (value < 0 || value > 500))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->has_wind_speed = present;
    out->wind_speed_kmh = present ? (float)value : 0.0f;
    if (!optional_integer(root, "wind_direction_deg", 0, 359, &present, &integer)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->has_wind_direction = present;
    out->wind_direction_deg = present ? (uint16_t)integer : 0xFFFF;
    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t weather_cache_encode(const core_weather_cache_t *cache, uint8_t *out,
                               size_t cap, size_t *out_len)
{
    if (cache == NULL || out == NULL || out_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    const char *provider = weather_provider_to_string(cache->provider);
    const char *condition = weather_condition_to_string(cache->condition);
    if (provider == NULL || condition == NULL
        || !coordinate_valid(cache->latitude, cache->longitude)
        || cache->fetched_at < 0 || cache->valid_until < cache->fetched_at
        || cache->provider_condition_code < -1
        || strlen(cache->location_name) > CORE_WEATHER_NAME_MAX - 1u
        || !temp_valid(cache->temperature_c)
        || (cache->has_temp_min && !temp_valid(cache->temp_min_c))
        || (cache->has_temp_max && !temp_valid(cache->temp_max_c))
        || (cache->has_humidity && cache->humidity_pct > 100)
        || (cache->has_wind_speed
            && (cache->wind_speed_kmh < 0 || cache->wind_speed_kmh > 500))
        || (cache->has_wind_direction && cache->wind_direction_deg > 359)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    bool ok = cJSON_AddStringToObject(root, "format", "nomi.weather-cache") != NULL
              && cJSON_AddNumberToObject(root, "format_version", 1) != NULL
              && cJSON_AddStringToObject(root, "provider", provider) != NULL;
    if (ok && cache->auto_location) {
        ok = cJSON_AddBoolToObject(root, "auto_location", true) != NULL;
    }
    cJSON *location = ok ? cJSON_AddObjectToObject(root, "location") : NULL;
    if (location == NULL) {
        ok = false;
    }
    if (ok) {
        ok = cJSON_AddNumberToObject(location, "latitude", cache->latitude) != NULL
             && cJSON_AddNumberToObject(location, "longitude",
                                        cache->longitude) != NULL;
        if (cache->location_name[0] != '\0') {
            ok = ok
                 && cJSON_AddStringToObject(location, "name",
                                            cache->location_name) != NULL;
        }
    }
    if (ok) {
        ok = cJSON_AddNumberToObject(root, "fetched_at",
                                     (double)cache->fetched_at) != NULL
             && cJSON_AddNumberToObject(root, "valid_until",
                                        (double)cache->valid_until) != NULL
             && cJSON_AddStringToObject(root, "condition", condition) != NULL
             && cJSON_AddNumberToObject(root, "provider_condition_code",
                                        cache->provider_condition_code) != NULL
             && cJSON_AddNumberToObject(root, "temperature_c",
                                        cache->temperature_c) != NULL;
    }
    if (ok && cache->observed_at > 0) {
        ok = cJSON_AddNumberToObject(root, "observed_at",
                                     (double)cache->observed_at) != NULL;
    }
    if (ok && cache->has_temp_min) {
        ok = cJSON_AddNumberToObject(root, "temp_min_c",
                                     cache->temp_min_c) != NULL;
    }
    if (ok && cache->has_temp_max) {
        ok = cJSON_AddNumberToObject(root, "temp_max_c",
                                     cache->temp_max_c) != NULL;
    }
    if (ok && cache->has_humidity) {
        ok = cJSON_AddNumberToObject(root, "humidity_pct",
                                     cache->humidity_pct) != NULL;
    }
    if (ok && cache->has_wind_speed) {
        ok = cJSON_AddNumberToObject(root, "wind_speed_kmh",
                                     cache->wind_speed_kmh) != NULL;
    }
    if (ok && cache->has_wind_direction) {
        ok = cJSON_AddNumberToObject(root, "wind_direction_deg",
                                     cache->wind_direction_deg) != NULL;
    }
    char *printed = ok ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    if (printed == NULL) {
        return ESP_ERR_NO_MEM;
    }
    size_t length = strlen(printed);
    esp_err_t error = ESP_OK;
    if (length > CORE_WEATHER_CACHE_MAX || length + 1 > cap) {
        error = ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    } else {
        memcpy(out, printed, length + 1);
        *out_len = length;
    }
    free(printed);
    return error;
}

esp_err_t weather_cache_validate(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    core_weather_cache_t cache = {0};
    return weather_cache_decode(data, len, &cache);
}
