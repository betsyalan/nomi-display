#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cJSON.h"
#include "nomi/weather_location.h"
#include "nomi/weather_parse.h"

static const cJSON *member(const cJSON *object, const char *key)
{
    if (!cJSON_IsObject(object)) {
        return NULL;
    }
    return cJSON_GetObjectItemCaseSensitive(object, key);
}

static int string_state(const cJSON *object, const char *key, const char **out)
{
    const cJSON *item = member(object, key);
    if (item == NULL || cJSON_IsNull(item)) {
        return -1;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return 0;
    }
    *out = item->valuestring;
    return 1;
}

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

esp_err_t weather_location_parse(const uint8_t *json, size_t len,
                                 weather_location_t *out)
{
    if (json == NULL || len == 0 || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!weather_json_depth_ok(json, len, CORE_WEATHER_JSON_MAX_DEPTH)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    cJSON *root = cJSON_ParseWithLength((const char *)json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const cJSON *success = member(root, "success");
    const cJSON *latitude = member(root, "latitude");
    const cJSON *longitude = member(root, "longitude");
    if (!cJSON_IsTrue(success) || !cJSON_IsNumber(latitude)
        || !cJSON_IsNumber(longitude)
        || !isfinite(latitude->valuedouble) || !isfinite(longitude->valuedouble)
        || latitude->valuedouble < -90.0 || latitude->valuedouble > 90.0
        || longitude->valuedouble < -180.0 || longitude->valuedouble > 180.0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const char *city = "";
    const char *region = "";
    const char *country = "";
    int state = string_state(root, "city", &city);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        city = "";
    }
    state = string_state(root, "region", &region);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        region = "";
    }
    state = string_state(root, "country", &country);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        country = "";
    }
    const char *name = city[0] != '\0' ? city
                       : (region[0] != '\0' ? region : country);
    weather_location_t parsed;
    memset(&parsed, 0, sizeof parsed);
    parsed.latitude = latitude->valuedouble;
    parsed.longitude = longitude->valuedouble;
    copy_name(parsed.location_name, sizeof parsed.location_name, name);
    cJSON_Delete(root);
    *out = parsed;
    return ESP_OK;
}

esp_err_t weather_location_fetch(weather_http_get_fn_t http_get, void *http_ctx,
                                 uint8_t *response_buf, size_t response_cap,
                                 weather_location_t *out)
{
    if (http_get == NULL || response_buf == NULL || response_cap == 0
        || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t cap = response_cap < CORE_WEATHER_GEOIP_RESPONSE_MAX
                     ? response_cap
                     : CORE_WEATHER_GEOIP_RESPONSE_MAX;
    core_net_http_get_t io = {0};
    io.url = CORE_WEATHER_GEOIP_URL;
    io.accept = "application/json";
    io.timeout_ms = CORE_WEATHER_HTTP_TIMEOUT_MS;
    io.response_buf = response_buf;
    io.response_cap = cap;
    esp_err_t error = http_get(http_ctx, &io);
    if (error != ESP_OK) {
        if (error == ESP_ERR_NOMI_TIMEOUT || error == ESP_ERR_NOMI_BUFFER_TOO_SMALL
            || error == ESP_ERR_NOMI_VALIDATION) {
            return error;
        }
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    if (io.http_status != 200) {
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    if (io.response_len == 0 || io.response_len > cap) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return weather_location_parse(response_buf, io.response_len, out);
}
