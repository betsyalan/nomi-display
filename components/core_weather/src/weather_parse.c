#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "nomi/weather_parse.h"

bool weather_json_depth_ok(const uint8_t *json, size_t len, size_t max_depth)
{
    if (json == NULL) {
        return false;
    }
    size_t depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (size_t i = 0; i < len; ++i) {
        unsigned char ch = json[i];
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
        } else if (ch == '{' || ch == '[') {
            depth += 1;
            if (depth > max_depth) {
                return false;
            }
        } else if ((ch == '}' || ch == ']') && depth > 0) {
            depth -= 1;
        }
    }
    return true;
}

static const char *condition_strings[] = {
    [CORE_WEATHER_COND_UNKNOWN] = "unknown",
    [CORE_WEATHER_COND_CLEAR] = "clear",
    [CORE_WEATHER_COND_PARTLY_CLOUDY] = "partly_cloudy",
    [CORE_WEATHER_COND_CLOUDY] = "cloudy",
    [CORE_WEATHER_COND_OVERCAST] = "overcast",
    [CORE_WEATHER_COND_RAIN] = "rain",
    [CORE_WEATHER_COND_SHOWER] = "shower",
    [CORE_WEATHER_COND_SNOW] = "snow",
    [CORE_WEATHER_COND_SLEET] = "sleet",
    [CORE_WEATHER_COND_FOG] = "fog",
    [CORE_WEATHER_COND_HAZE] = "haze",
    [CORE_WEATHER_COND_WINDY] = "windy",
    [CORE_WEATHER_COND_THUNDERSTORM] = "thunderstorm",
};

static const char *provider_strings[] = {
    [CORE_WEATHER_PROVIDER_NONE] = NULL,
    [CORE_WEATHER_PROVIDER_TENCENT] = "tencent",
    [CORE_WEATHER_PROVIDER_OPEN_METEO] = "open_meteo",
};

const char *weather_condition_to_string(core_weather_cond_t condition)
{
    size_t count = sizeof condition_strings / sizeof condition_strings[0];
    if ((size_t)condition >= count) {
        return NULL;
    }
    return condition_strings[condition];
}

bool weather_condition_from_string(const char *text, core_weather_cond_t *out)
{
    if (text == NULL || out == NULL) {
        return false;
    }
    for (size_t i = 0; i < sizeof condition_strings / sizeof condition_strings[0];
         ++i) {
        if (condition_strings[i] != NULL
            && strcmp(text, condition_strings[i]) == 0) {
            *out = (core_weather_cond_t)i;
            return true;
        }
    }
    return false;
}

const char *weather_provider_to_string(core_weather_provider_t provider)
{
    size_t count = sizeof provider_strings / sizeof provider_strings[0];
    if ((size_t)provider >= count) {
        return NULL;
    }
    return provider_strings[provider];
}

bool weather_provider_from_string(const char *text, core_weather_provider_t *out)
{
    if (text == NULL || out == NULL) {
        return false;
    }
    for (size_t i = 0; i < sizeof provider_strings / sizeof provider_strings[0];
         ++i) {
        if (provider_strings[i] != NULL
            && strcmp(text, provider_strings[i]) == 0) {
            *out = (core_weather_provider_t)i;
            return true;
        }
    }
    return false;
}

core_weather_cond_t weather_condition_from_wmo(int code)
{
    switch (code) {
    case 0:
        return CORE_WEATHER_COND_CLEAR;
    case 1:
    case 2:
        return CORE_WEATHER_COND_PARTLY_CLOUDY;
    case 3:
        return CORE_WEATHER_COND_OVERCAST;
    case 45:
    case 48:
        return CORE_WEATHER_COND_FOG;
    case 51:
    case 53:
    case 55:
    case 61:
    case 63:
    case 65:
        return CORE_WEATHER_COND_RAIN;
    case 56:
    case 57:
    case 66:
    case 67:
        return CORE_WEATHER_COND_SLEET;
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
        return CORE_WEATHER_COND_SNOW;
    case 80:
    case 81:
    case 82:
        return CORE_WEATHER_COND_SHOWER;
    case 95:
    case 96:
    case 99:
        return CORE_WEATHER_COND_THUNDERSTORM;
    default:
        return CORE_WEATHER_COND_UNKNOWN;
    }
}

core_weather_cond_t weather_condition_from_tencent(const char *description)
{
    if (description == NULL) {
        return CORE_WEATHER_COND_UNKNOWN;
    }
    if (strstr(description, "雷") != NULL || strstr(description, "冰雹") != NULL) {
        return CORE_WEATHER_COND_THUNDERSTORM;
    }
    if (strstr(description, "雨夹雪") != NULL || strstr(description, "冻雨") != NULL
        || strstr(description, "雨雪") != NULL) {
        return CORE_WEATHER_COND_SLEET;
    }
    if (strstr(description, "阵雨") != NULL) {
        return CORE_WEATHER_COND_SHOWER;
    }
    if (strstr(description, "雨") != NULL) {
        return CORE_WEATHER_COND_RAIN;
    }
    if (strstr(description, "雪") != NULL) {
        return CORE_WEATHER_COND_SNOW;
    }
    if (strstr(description, "雾") != NULL) {
        return CORE_WEATHER_COND_FOG;
    }
    if (strstr(description, "霾") != NULL || strstr(description, "沙") != NULL
        || strstr(description, "尘") != NULL) {
        return CORE_WEATHER_COND_HAZE;
    }
    if (strstr(description, "阴") != NULL) {
        return CORE_WEATHER_COND_OVERCAST;
    }
    if (strstr(description, "多云") != NULL || strstr(description, "少云") != NULL
        || strstr(description, "晴间多云") != NULL) {
        return CORE_WEATHER_COND_PARTLY_CLOUDY;
    }
    if (strstr(description, "晴") != NULL) {
        return CORE_WEATHER_COND_CLEAR;
    }
    if (strstr(description, "风") != NULL) {
        return CORE_WEATHER_COND_WINDY;
    }
    return CORE_WEATHER_COND_UNKNOWN;
}

static const cJSON *member(const cJSON *object, const char *key)
{
    if (!cJSON_IsObject(object)) {
        return NULL;
    }
    return cJSON_GetObjectItemCaseSensitive(object, key);
}

static int number_state(const cJSON *object, const char *key, double *out)
{
    const cJSON *item = member(object, key);
    if (item == NULL || cJSON_IsNull(item)) {
        return -1;
    }
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)) {
        return 0;
    }
    *out = item->valuedouble;
    return 1;
}

static int text_number_state(const cJSON *item, double *out)
{
    if (item == NULL || cJSON_IsNull(item)) {
        return -1;
    }
    if (cJSON_IsNumber(item)) {
        if (!isfinite(item->valuedouble)) {
            return 0;
        }
        *out = item->valuedouble;
        return 1;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    const char *text = item->valuestring;
    double value = strtod(text, &end);
    if (end == text || errno == ERANGE || !isfinite(value)) {
        return 0;
    }
    while (*end == ' ' || *end == '\t') {
        end += 1;
    }
    if (*end != '\0') {
        return 0;
    }
    *out = value;
    return 1;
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

static bool temp_valid(double value)
{
    return isfinite(value) && value >= -100.0 && value <= 100.0;
}

static bool leading_int(const char *text, int *out)
{
    if (text == NULL) {
        return false;
    }
    while (*text != '\0' && isspace((unsigned char)*text)) {
        text += 1;
    }
    if (!isdigit((unsigned char)*text) && *text != '-') {
        return false;
    }
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text || value < -100000 || value > 100000) {
        return false;
    }
    *out = (int)value;
    return true;
}

static bool full_int(const char *text, int *out)
{
    if (text == NULL) {
        return false;
    }
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text) {
        return false;
    }
    while (*end == ' ' || *end == '\t') {
        end += 1;
    }
    if (*end != '\0' || value < -32768 || value > 32767) {
        return false;
    }
    *out = (int)value;
    return true;
}

static int wind_kph_from_power(const char *text, float *out)
{
    static const int level_kph[] = {0, 2, 7, 16, 24, 34, 44, 56, 68, 80};
    if (text == NULL || text[0] == '\0') {
        return -1;
    }
    if (strstr(text, "微风") != NULL) {
        *out = 2.0f;
        return 1;
    }
    if (strstr(text, "无风") != NULL) {
        *out = 0.0f;
        return 1;
    }
    int level = 0;
    if (!leading_int(text, &level)) {
        return 0;
    }
    if (level < 1 || level > 9) {
        return 0;
    }
    *out = (float)level_kph[level];
    return 1;
}

static bool direction_from_name(const char *text, uint16_t *out)
{
    if (text == NULL) {
        return false;
    }
    if (strstr(text, "东北") != NULL) {
        *out = 45;
    } else if (strstr(text, "东南") != NULL) {
        *out = 135;
    } else if (strstr(text, "西南") != NULL) {
        *out = 225;
    } else if (strstr(text, "西北") != NULL) {
        *out = 315;
    } else if (strstr(text, "北") != NULL) {
        *out = 0;
    } else if (strstr(text, "东") != NULL) {
        *out = 90;
    } else if (strstr(text, "南") != NULL) {
        *out = 180;
    } else if (strstr(text, "西") != NULL) {
        *out = 270;
    } else {
        return false;
    }
    return true;
}

static int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = (unsigned)(year - era * 400);
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static int64_t civil_epoch(int year, int month, int day, int hour, int minute,
                           int second)
{
    if (year < 1900 || month < 1 || month > 12 || day < 1 || day > 31
        || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0
        || second > 59) {
        return 0;
    }
    int64_t days = days_from_civil(year, (unsigned)month, (unsigned)day);
    return days * 86400 + hour * 3600 + minute * 60 + second;
}

static int64_t parse_open_meteo_observed(const cJSON *root)
{
    const cJSON *current = member(root, "current");
    const char *time_text = NULL;
    if (string_state(current, "time", &time_text) != 1) {
        return 0;
    }
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    int parsed = sscanf(time_text, "%d-%d-%dT%d:%d:%d", &year, &month, &day,
                        &hour, &minute, &second);
    if (parsed < 5) {
        return 0;
    }
    if (parsed == 5) {
        second = 0;
    }
    double offset = 0;
    int offset_state = number_state(root, "utc_offset_seconds", &offset);
    if (offset_state != 1 || !isfinite(offset) || offset < -86400
        || offset > 86400) {
        return 0;
    }
    int64_t local = civil_epoch(year, month, day, hour, minute, second);
    if (local == 0) {
        return 0;
    }
    return local - (int64_t)offset;
}

static int64_t parse_tencent_observed(const cJSON *observe)
{
    const char *update = NULL;
    if (string_state(observe, "update_time", &update) != 1) {
        return 0;
    }
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    if (sscanf(update, "%4d%2d%2d%2d%2d", &year, &month, &day, &hour,
               &minute) != 5) {
        return 0;
    }
    int64_t local = civil_epoch(year, month, day, hour, minute, 0);
    return local > 0 ? local - 28800 : 0;
}

esp_err_t weather_parse_open_meteo(const uint8_t *json, size_t len,
                                   weather_observation_t *out)
{
    if (json == NULL || len == 0 || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!weather_json_depth_ok(json, len, CORE_WEATHER_JSON_MAX_DEPTH)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memset(out, 0, sizeof *out);
    out->condition = CORE_WEATHER_COND_UNKNOWN;
    out->provider_condition_code = -1;
    out->temp_min_c = NAN;
    out->temp_max_c = NAN;
    out->wind_direction_deg = 0xFFFF;
    cJSON *root = cJSON_ParseWithLength((const char *)json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const cJSON *current = member(root, "current");
    if (!cJSON_IsObject(current)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    double temperature = 0;
    double weather_code = 0;
    if (number_state(current, "temperature_2m", &temperature) != 1
        || !temp_valid(temperature)
        || number_state(current, "weather_code", &weather_code) != 1
        || weather_code != floor(weather_code) || weather_code < -32768
        || weather_code > 32767) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->temperature_c = (float)temperature;
    out->provider_condition_code = (int16_t)(int)weather_code;
    out->condition = weather_condition_from_wmo((int)weather_code);

    double value = 0;
    int state = number_state(current, "relative_humidity_2m", &value);
    if (state == 0 || (state == 1 && (value < 0 || value > 100
                                      || value != floor(value)))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_humidity = true;
        out->humidity_pct = (uint8_t)value;
    }
    state = number_state(current, "wind_speed_10m", &value);
    if (state == 0 || (state == 1 && (value < 0 || value > 500))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_wind_speed = true;
        out->wind_speed_kmh = (float)value;
    }
    state = number_state(current, "wind_direction_10m", &value);
    if (state == 0 || (state == 1 && (value < 0 || value > 359
                                      || value != floor(value)))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_wind_direction = true;
        out->wind_direction_deg = (uint16_t)value;
    }

    const cJSON *daily = member(root, "daily");
    if (daily != NULL && !cJSON_IsNull(daily) && !cJSON_IsObject(daily)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (cJSON_IsObject(daily)) {
        const cJSON *max = member(daily, "temperature_2m_max");
        if (max != NULL && !cJSON_IsNull(max)) {
            if (!cJSON_IsArray(max) || cJSON_GetArraySize(max) < 1) {
                cJSON_Delete(root);
                return ESP_ERR_NOMI_VALIDATION;
            }
            const cJSON *item = cJSON_GetArrayItem(max, 0);
            if (cJSON_IsNull(item)) {
                /* Optional daily field explicitly unknown. */
            } else if (!cJSON_IsNumber(item) || !temp_valid(item->valuedouble)) {
                cJSON_Delete(root);
                return ESP_ERR_NOMI_VALIDATION;
            } else {
                out->has_temp_max = true;
                out->temp_max_c = (float)item->valuedouble;
            }
        }
        const cJSON *min = member(daily, "temperature_2m_min");
        if (min != NULL && !cJSON_IsNull(min)) {
            if (!cJSON_IsArray(min) || cJSON_GetArraySize(min) < 1) {
                cJSON_Delete(root);
                return ESP_ERR_NOMI_VALIDATION;
            }
            const cJSON *item = cJSON_GetArrayItem(min, 0);
            if (cJSON_IsNull(item)) {
                /* Optional daily field explicitly unknown. */
            } else if (!cJSON_IsNumber(item) || !temp_valid(item->valuedouble)) {
                cJSON_Delete(root);
                return ESP_ERR_NOMI_VALIDATION;
            } else {
                out->has_temp_min = true;
                out->temp_min_c = (float)item->valuedouble;
            }
        }
    }
    out->observed_at = parse_open_meteo_observed(root);
    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t weather_parse_tencent(const uint8_t *json, size_t len,
                                weather_observation_t *out)
{
    if (json == NULL || len == 0 || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!weather_json_depth_ok(json, len, CORE_WEATHER_JSON_MAX_DEPTH)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memset(out, 0, sizeof *out);
    out->condition = CORE_WEATHER_COND_UNKNOWN;
    out->provider_condition_code = -1;
    out->temp_min_c = NAN;
    out->temp_max_c = NAN;
    out->wind_direction_deg = 0xFFFF;
    cJSON *root = cJSON_ParseWithLength((const char *)json, len);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    double status = 0;
    if (number_state(root, "status", &status) != 1 || status != 200) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const cJSON *data = member(root, "data");
    const cJSON *observe = member(data, "observe");
    if (!cJSON_IsObject(observe)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const cJSON *degree = member(observe, "degree");
    double temperature = 0;
    if (text_number_state(degree, &temperature) != 1
        || !temp_valid(temperature)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->temperature_c = (float)temperature;
    const cJSON *humidity = member(observe, "humidity");
    double value = 0;
    int state = text_number_state(humidity, &value);
    if (state == 0 || (state == 1 && (value < 0 || value > 100
                                      || value != floor(value)))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_humidity = true;
        out->humidity_pct = (uint8_t)value;
    }
    const char *wind_power = NULL;
    int wind_state = string_state(observe, "wind_power", &wind_power);
    if (wind_state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (wind_state == 1) {
        float kph = 0;
        int wind = wind_kph_from_power(wind_power, &kph);
        if (wind == 0) {
            cJSON_Delete(root);
            return ESP_ERR_NOMI_VALIDATION;
        }
        if (wind == 1) {
            out->has_wind_speed = true;
            out->wind_speed_kmh = kph;
        }
    }
    const char *direction = NULL;
    int direction_state = string_state(observe, "wind_direction_name", &direction);
    if (direction_state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (direction_state == 1 && direction_from_name(direction, &out->wind_direction_deg)) {
        out->has_wind_direction = true;
    } else {
        out->wind_direction_deg = 0xFFFF;
    }

    const cJSON *forecast = member(data, "forecast_24h");
    const cJSON *today = member(forecast, "0");
    if (!cJSON_IsObject(today)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const char *day_weather = NULL;
    int weather_state = string_state(today, "day_weather", &day_weather);
    if (weather_state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    const char *weather = NULL;
    int observe_weather_state = string_state(observe, "weather", &weather);
    if (observe_weather_state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (weather_state != 1 || day_weather[0] == '\0') {
        day_weather = observe_weather_state == 1 ? weather : NULL;
    }
    if (day_weather == NULL) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    out->condition = weather_condition_from_tencent(day_weather);

    const cJSON *max = member(today, "max_degree");
    state = text_number_state(max, &value);
    if (state == 0 || (state == 1 && !temp_valid(value))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_temp_max = true;
        out->temp_max_c = (float)value;
    }
    const cJSON *min = member(today, "min_degree");
    state = text_number_state(min, &value);
    if (state == 0 || (state == 1 && !temp_valid(value))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state == 1) {
        out->has_temp_min = true;
        out->temp_min_c = (float)value;
    }
    const char *code_text = NULL;
    int code_state = string_state(today, "day_weather_code", &code_text);
    if (code_state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (code_state != 1) {
        code_state = string_state(observe, "weather_code", &code_text);
    }
    if (code_state == 1) {
        int code = 0;
        if (full_int(code_text, &code)) {
            out->provider_condition_code = (int16_t)code;
        }
    }
    out->observed_at = parse_tencent_observed(observe);
    cJSON_Delete(root);
    return ESP_OK;
}

static esp_err_t copy_text(char *out, size_t cap, const char *text)
{
    if (out == NULL || cap == 0 || text == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t length = strlen(text);
    if (length + 1 > cap) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    memcpy(out, text, length + 1);
    return ESP_OK;
}

esp_err_t weather_parse_geocode(const uint8_t *json, size_t len,
                                char *province, size_t province_cap,
                                char *city, size_t city_cap)
{
    if (json == NULL || len == 0 || province == NULL || province_cap == 0
        || city == NULL || city_cap == 0) {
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
    const char *principal = "";
    const char *city_text = "";
    const char *locality = "";
    int state = string_state(root, "principalSubdivision", &principal);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        principal = "";
    }
    state = string_state(root, "city", &city_text);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        city_text = "";
    }
    state = string_state(root, "locality", &locality);
    if (state == 0) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (state != 1) {
        locality = "";
    }
    if (city_text[0] == '\0') {
        city_text = locality;
    }
    if (principal[0] == '\0') {
        principal = city_text;
    }
    if (city_text[0] == '\0') {
        city_text = principal;
    }
    if (principal[0] == '\0' || city_text[0] == '\0') {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = copy_text(province, province_cap, principal);
    if (error == ESP_OK) {
        error = copy_text(city, city_cap, city_text);
    }
    cJSON_Delete(root);
    return error;
}
