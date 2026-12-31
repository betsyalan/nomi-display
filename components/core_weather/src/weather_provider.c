#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/weather_parse.h"
#include "nomi/weather_provider.h"

#define PROVIDER_URL_MAX 512u
#define GEOCODE_NAME_MAX 96u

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

static esp_err_t build_url(char *out, size_t cap, int required)
{
    (void)out;
    if (required < 0 || (size_t)required >= cap
        || (size_t)required > PROVIDER_URL_MAX) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    return ESP_OK;
}

esp_err_t weather_provider_build_open_meteo_url(double latitude, double longitude,
                                                char *out, size_t cap)
{
    if (out == NULL || cap == 0 || !isfinite(latitude) || !isfinite(longitude)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    int required = snprintf(out, cap,
                            "https://api.open-meteo.com/v1/forecast?latitude=%.4f"
                            "&longitude=%.4f&current=temperature_2m,"
                            "relative_humidity_2m,weather_code,wind_speed_10m,"
                            "wind_direction_10m&daily=temperature_2m_max,"
                            "temperature_2m_min&forecast_days=1&timezone=auto",
                            latitude, longitude);
    return build_url(out, cap, required);
}

esp_err_t weather_provider_build_geocode_url(double latitude, double longitude,
                                              char *out, size_t cap)
{
    if (out == NULL || cap == 0 || !isfinite(latitude) || !isfinite(longitude)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    int required = snprintf(out, cap,
                            "https://api.bigdatacloud.net/data/reverse-geocode-"
                            "client?latitude=%.4f&longitude=%.4f&"
                            "localityLanguage=zh",
                            latitude, longitude);
    return build_url(out, cap, required);
}

static bool url_encode(const char *text, char *out, size_t cap)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    if (text == NULL || out == NULL || cap == 0) {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; ++p) {
        bool unreserved = (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')
                          || (*p >= '0' && *p <= '9') || *p == '-' || *p == '.'
                          || *p == '_' || *p == '~';
        if (unreserved) {
            if (used + 1 >= cap) {
                return false;
            }
            out[used++] = (char)*p;
        } else {
            if (used + 3 >= cap) {
                return false;
            }
            out[used++] = '%';
            out[used++] = hex[*p >> 4];
            out[used++] = hex[*p & 0x0Fu];
        }
    }
    out[used] = '\0';
    return true;
}

esp_err_t weather_provider_build_tencent_url(const char *province,
                                              const char *city, char *out,
                                              size_t cap)
{
    if (province == NULL || city == NULL || out == NULL || cap == 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char encoded_province[GEOCODE_NAME_MAX * 3 + 1];
    char encoded_city[GEOCODE_NAME_MAX * 3 + 1];
    if (!url_encode(province, encoded_province, sizeof encoded_province)
        || !url_encode(city, encoded_city, sizeof encoded_city)) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    int required = snprintf(out, cap,
                            "https://wis.qq.com/weather/common?source=pc&"
                            "weather_type=observe%%7Cforecast_24h&province=%s&"
                            "city=%s",
                            encoded_province, encoded_city);
    return build_url(out, cap, required);
}

static esp_err_t do_http(weather_http_get_fn_t http_get, void *http_ctx,
                         const char *url, uint8_t *response_buf,
                         size_t response_cap, size_t *out_len)
{
    core_net_http_get_t io = {0};
    io.url = url;
    io.accept = "application/json";
    io.timeout_ms = CORE_WEATHER_HTTP_TIMEOUT_MS;
    io.response_buf = response_buf;
    io.response_cap = response_cap;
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
    if (io.response_len == 0 || io.response_len > response_cap) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    *out_len = io.response_len;
    return ESP_OK;
}

static void init_result(weather_provider_result_t *out)
{
    memset(out, 0, sizeof *out);
    out->provider = CORE_WEATHER_PROVIDER_NONE;
    out->observation.condition = CORE_WEATHER_COND_UNKNOWN;
    out->observation.provider_condition_code = -1;
    out->observation.temp_min_c = NAN;
    out->observation.temp_max_c = NAN;
    out->observation.wind_direction_deg = 0xFFFF;
}

static esp_err_t fetch_open_meteo(const core_weather_settings_t *settings,
                                  weather_http_get_fn_t http_get,
                                  void *http_ctx, uint8_t *response_buf,
                                  size_t response_cap,
                                  weather_provider_result_t *out)
{
    char url[PROVIDER_URL_MAX + 1];
    esp_err_t error = weather_provider_build_open_meteo_url(
        settings->latitude, settings->longitude, url, sizeof url);
    if (error != ESP_OK) {
        return error;
    }
    size_t response_len = 0;
    error = do_http(http_get, http_ctx, url, response_buf, response_cap,
                    &response_len);
    if (error != ESP_OK) {
        return error;
    }
    weather_observation_t observation = {0};
    error = weather_parse_open_meteo(response_buf, response_len, &observation);
    if (error != ESP_OK) {
        return error;
    }
    out->provider = CORE_WEATHER_PROVIDER_OPEN_METEO;
    out->observation = observation;
    copy_name(out->location_name, sizeof out->location_name,
              settings->location_name);
    return ESP_OK;
}

static esp_err_t fetch_tencent(const core_weather_settings_t *settings,
                               weather_http_get_fn_t http_get,
                               void *http_ctx, uint8_t *response_buf,
                               size_t response_cap,
                               weather_provider_result_t *out)
{
    char url[PROVIDER_URL_MAX + 1];
    esp_err_t error = weather_provider_build_geocode_url(
        settings->latitude, settings->longitude, url, sizeof url);
    if (error != ESP_OK) {
        return error;
    }
    size_t response_len = 0;
    error = do_http(http_get, http_ctx, url, response_buf, response_cap,
                    &response_len);
    if (error != ESP_OK) {
        return error;
    }
    char province[GEOCODE_NAME_MAX] = {0};
    char city[GEOCODE_NAME_MAX] = {0};
    error = weather_parse_geocode(response_buf, response_len, province,
                                  sizeof province, city, sizeof city);
    if (error != ESP_OK) {
        return error;
    }
    error = weather_provider_build_tencent_url(province, city, url, sizeof url);
    if (error != ESP_OK) {
        return error;
    }
    error = do_http(http_get, http_ctx, url, response_buf, response_cap,
                    &response_len);
    if (error != ESP_OK) {
        return error;
    }
    weather_observation_t observation = {0};
    error = weather_parse_tencent(response_buf, response_len, &observation);
    if (error != ESP_OK) {
        return error;
    }
    out->provider = CORE_WEATHER_PROVIDER_TENCENT;
    out->observation = observation;
    const char *name = settings->location_name[0] != '\0' ? settings->location_name
                                                          : city;
    copy_name(out->location_name, sizeof out->location_name, name);
    return ESP_OK;
}

esp_err_t weather_provider_fetch(weather_provider_setting_t requested,
                                 const core_weather_settings_t *settings,
                                 weather_http_get_fn_t http_get,
                                 void *http_ctx, uint8_t *response_buf,
                                 size_t response_cap,
                                 weather_provider_result_t *out)
{
    if (settings == NULL || http_get == NULL || response_buf == NULL
        || response_cap == 0 || out == NULL || !settings->has_location
        || !isfinite(settings->latitude) || !isfinite(settings->longitude)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    init_result(out);
    if (requested == WEATHER_PROVIDER_OPEN_METEO) {
        return fetch_open_meteo(settings, http_get, http_ctx, response_buf,
                                response_cap, out);
    }
    if (requested == WEATHER_PROVIDER_TENCENT) {
        return fetch_tencent(settings, http_get, http_ctx, response_buf,
                             response_cap, out);
    }
    if (requested != WEATHER_PROVIDER_AUTO) {
        return ESP_ERR_NOMI_UNSUPPORTED;
    }
    esp_err_t error = fetch_tencent(settings, http_get, http_ctx, response_buf,
                                    response_cap, out);
    if (error == ESP_OK) {
        return ESP_OK;
    }
    init_result(out);
    return fetch_open_meteo(settings, http_get, http_ctx, response_buf,
                            response_cap, out);
}
