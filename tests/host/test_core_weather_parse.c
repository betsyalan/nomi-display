#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/weather_cache.h"
#include "nomi/weather_internal.h"
#include "nomi/weather_parse.h"
#include "nomi/weather_location.h"
#include "nomi/storage_internal.h"
#include "test_support.h"
#include "weather_fixtures.h"

static int test_condition_and_provider_strings(void)
{
    static const struct {
        core_weather_cond_t value;
        const char *text;
    } conditions[] = {
        {CORE_WEATHER_COND_UNKNOWN, "unknown"},
        {CORE_WEATHER_COND_CLEAR, "clear"},
        {CORE_WEATHER_COND_PARTLY_CLOUDY, "partly_cloudy"},
        {CORE_WEATHER_COND_CLOUDY, "cloudy"},
        {CORE_WEATHER_COND_OVERCAST, "overcast"},
        {CORE_WEATHER_COND_RAIN, "rain"},
        {CORE_WEATHER_COND_SHOWER, "shower"},
        {CORE_WEATHER_COND_SNOW, "snow"},
        {CORE_WEATHER_COND_SLEET, "sleet"},
        {CORE_WEATHER_COND_FOG, "fog"},
        {CORE_WEATHER_COND_HAZE, "haze"},
        {CORE_WEATHER_COND_WINDY, "windy"},
        {CORE_WEATHER_COND_THUNDERSTORM, "thunderstorm"},
    };
    for (size_t i = 0; i < sizeof conditions / sizeof conditions[0]; ++i) {
        TEST_ASSERT(strcmp(weather_condition_to_string(conditions[i].value),
                           conditions[i].text) == 0);
        core_weather_cond_t parsed = CORE_WEATHER_COND_UNKNOWN;
        TEST_ASSERT(weather_condition_from_string(conditions[i].text, &parsed));
        TEST_ASSERT(parsed == conditions[i].value);
    }
    TEST_ASSERT(weather_condition_to_string((core_weather_cond_t)99) == NULL);
    TEST_ASSERT(!weather_condition_from_string("bogus", NULL));
    TEST_ASSERT(strcmp(weather_provider_to_string(CORE_WEATHER_PROVIDER_TENCENT),
                       "tencent") == 0);
    TEST_ASSERT(strcmp(weather_provider_to_string(CORE_WEATHER_PROVIDER_OPEN_METEO),
                       "open_meteo") == 0);
    TEST_ASSERT(weather_provider_to_string(CORE_WEATHER_PROVIDER_NONE) == NULL);
    core_weather_provider_t provider = CORE_WEATHER_PROVIDER_NONE;
    TEST_ASSERT(weather_provider_from_string("open_meteo", &provider));
    TEST_ASSERT(provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(!weather_provider_from_string("auto", &provider));
    return 0;
}

static int test_wmo_and_tencent_description_mapping(void)
{
    TEST_ASSERT(weather_condition_from_wmo(0) == CORE_WEATHER_COND_CLEAR);
    TEST_ASSERT(weather_condition_from_wmo(1) == CORE_WEATHER_COND_PARTLY_CLOUDY);
    TEST_ASSERT(weather_condition_from_wmo(2) == CORE_WEATHER_COND_PARTLY_CLOUDY);
    TEST_ASSERT(weather_condition_from_wmo(3) == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(weather_condition_from_wmo(45) == CORE_WEATHER_COND_FOG);
    TEST_ASSERT(weather_condition_from_wmo(48) == CORE_WEATHER_COND_FOG);
    TEST_ASSERT(weather_condition_from_wmo(51) == CORE_WEATHER_COND_RAIN);
    TEST_ASSERT(weather_condition_from_wmo(55) == CORE_WEATHER_COND_RAIN);
    TEST_ASSERT(weather_condition_from_wmo(56) == CORE_WEATHER_COND_SLEET);
    TEST_ASSERT(weather_condition_from_wmo(61) == CORE_WEATHER_COND_RAIN);
    TEST_ASSERT(weather_condition_from_wmo(66) == CORE_WEATHER_COND_SLEET);
    TEST_ASSERT(weather_condition_from_wmo(71) == CORE_WEATHER_COND_SNOW);
    TEST_ASSERT(weather_condition_from_wmo(77) == CORE_WEATHER_COND_SNOW);
    TEST_ASSERT(weather_condition_from_wmo(80) == CORE_WEATHER_COND_SHOWER);
    TEST_ASSERT(weather_condition_from_wmo(85) == CORE_WEATHER_COND_SNOW);
    TEST_ASSERT(weather_condition_from_wmo(95) == CORE_WEATHER_COND_THUNDERSTORM);
    TEST_ASSERT(weather_condition_from_wmo(99) == CORE_WEATHER_COND_THUNDERSTORM);
    TEST_ASSERT(weather_condition_from_wmo(42) == CORE_WEATHER_COND_UNKNOWN);
    TEST_ASSERT(weather_condition_from_tencent("晴") == CORE_WEATHER_COND_CLEAR);
    TEST_ASSERT(weather_condition_from_tencent("多云") == CORE_WEATHER_COND_PARTLY_CLOUDY);
    TEST_ASSERT(weather_condition_from_tencent("晴间多云") == CORE_WEATHER_COND_PARTLY_CLOUDY);
    TEST_ASSERT(weather_condition_from_tencent("阴") == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(weather_condition_from_tencent("阵雨") == CORE_WEATHER_COND_SHOWER);
    TEST_ASSERT(weather_condition_from_tencent("大雨") == CORE_WEATHER_COND_RAIN);
    TEST_ASSERT(weather_condition_from_tencent("雨夹雪") == CORE_WEATHER_COND_SLEET);
    TEST_ASSERT(weather_condition_from_tencent("大雪") == CORE_WEATHER_COND_SNOW);
    TEST_ASSERT(weather_condition_from_tencent("浓雾") == CORE_WEATHER_COND_FOG);
    TEST_ASSERT(weather_condition_from_tencent("扬沙") == CORE_WEATHER_COND_HAZE);
    TEST_ASSERT(weather_condition_from_tencent("雷阵雨") == CORE_WEATHER_COND_THUNDERSTORM);
    TEST_ASSERT(weather_condition_from_tencent("冰雹") == CORE_WEATHER_COND_THUNDERSTORM);
    TEST_ASSERT(weather_condition_from_tencent("大风") == CORE_WEATHER_COND_WINDY);
    TEST_ASSERT(weather_condition_from_tencent("未知") == CORE_WEATHER_COND_UNKNOWN);
    return 0;
}

static int test_open_meteo_parse(void)
{
    weather_observation_t obs = {0};
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)WEATHER_OPEN_METEO_OK,
                                         strlen(WEATHER_OPEN_METEO_OK), &obs)
                == ESP_OK);
    TEST_ASSERT(obs.condition == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(obs.provider_condition_code == 3);
    TEST_ASSERT(obs.temperature_c == 7.2f && obs.temp_min_c == 3.7f
                && obs.temp_max_c == 12.2f);
    TEST_ASSERT(obs.humidity_pct == 83 && obs.wind_speed_kmh == 17.8f
                && obs.wind_direction_deg == 336);
    TEST_ASSERT(obs.observed_at == EPOCH_2026_12_31_18_15_LOCAL);

    obs = (weather_observation_t){0};
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)WEATHER_OPEN_METEO_MINIMAL,
                                         strlen(WEATHER_OPEN_METEO_MINIMAL), &obs)
                == ESP_OK);
    TEST_ASSERT(isnan(obs.temp_min_c) && isnan(obs.temp_max_c));
    TEST_ASSERT(!obs.has_humidity && obs.humidity_pct == 0);
    TEST_ASSERT(!obs.has_wind_speed && obs.wind_speed_kmh == 0.0f);
    TEST_ASSERT(!obs.has_wind_direction && obs.wind_direction_deg == 0xFFFF);
    TEST_ASSERT(obs.observed_at == 0);

    TEST_ASSERT(weather_parse_open_meteo(NULL, 0, &obs) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)"{}", 2, &obs)
                == ESP_ERR_NOMI_VALIDATION);
    const char *bad = "{\"current\":{\"temperature_2m\":999,"
                      "\"weather_code\":3}}";
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)bad, strlen(bad), &obs)
                == ESP_ERR_NOMI_VALIDATION);
    const char *unknown = "{\"current\":{\"temperature_2m\":7.2,"
                          "\"weather_code\":42}}";
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)unknown, strlen(unknown), &obs)
                == ESP_OK);
    TEST_ASSERT(obs.condition == CORE_WEATHER_COND_UNKNOWN
                && obs.provider_condition_code == 42);
    const char *no_offset =
        "{\"current\":{\"time\":\"2026-12-31T18:15\","
        "\"temperature_2m\":7.2,\"weather_code\":3}}";
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)no_offset,
                                         strlen(no_offset), &obs)
                == ESP_OK);
    TEST_ASSERT(obs.observed_at == 0);
    const char *deep =
        "{\"current\":{\"temperature_2m\":7.2,\"weather_code\":3,"
        "\"extra\":[[[[[[[[[1]]]]]]]]]}}";
    TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)deep, strlen(deep), &obs)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_tencent_parse(void)
{
    weather_observation_t obs = {0};
    TEST_ASSERT(weather_parse_tencent((const uint8_t *)WEATHER_TENCENT_OK,
                                      strlen(WEATHER_TENCENT_OK), &obs) == ESP_OK);
    TEST_ASSERT(obs.condition == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(obs.provider_condition_code == 2);
    TEST_ASSERT(obs.temperature_c == 7.0f && obs.temp_min_c == 6.0f
                && obs.temp_max_c == 12.0f);
    TEST_ASSERT(obs.humidity_pct == 75 && obs.wind_speed_kmh == 24.0f
                && obs.wind_direction_deg == 180);
    TEST_ASSERT(obs.observed_at == EPOCH_2026_12_31_18_00_LOCAL);
    const char *bad_status = "{\"status\":500,\"data\":{}}";
    TEST_ASSERT(weather_parse_tencent((const uint8_t *)bad_status, strlen(bad_status),
                                      &obs) == ESP_ERR_NOMI_VALIDATION);
    const char *missing = "{\"status\":200,\"data\":{\"observe\":{}}}";
    TEST_ASSERT(weather_parse_tencent((const uint8_t *)missing, strlen(missing),
                                      &obs) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_geocode_parse(void)
{
    char province[32] = {0};
    char city[32] = {0};
    TEST_ASSERT(weather_parse_geocode((const uint8_t *)WEATHER_GEOCODE_OK,
                                      strlen(WEATHER_GEOCODE_OK), province,
                                      sizeof province, city, sizeof city) == ESP_OK);
    TEST_ASSERT(strcmp(province, "测试省") == 0 && strcmp(city, "测试市") == 0);
    TEST_ASSERT(weather_parse_geocode((const uint8_t *)WEATHER_GEOCODE_CITY_FALLBACK,
                                      strlen(WEATHER_GEOCODE_CITY_FALLBACK), province,
                                      sizeof province, city, sizeof city) == ESP_OK);
    TEST_ASSERT(strcmp(city, "测试区") == 0);
    TEST_ASSERT(weather_parse_geocode((const uint8_t *)WEATHER_GEOCODE_PROVINCE_FALLBACK,
                                      strlen(WEATHER_GEOCODE_PROVINCE_FALLBACK), province,
                                      sizeof province, city, sizeof city) == ESP_OK);
    TEST_ASSERT(strcmp(province, "测试市") == 0 && strcmp(city, "测试市") == 0);
    TEST_ASSERT(weather_parse_geocode((const uint8_t *)WEATHER_GEOCODE_EMPTY,
                                      strlen(WEATHER_GEOCODE_EMPTY), province,
                                      sizeof province, city, sizeof city)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_cache_codec(void)
{
    core_weather_cache_t cache = {0};
    TEST_ASSERT(weather_cache_decode((const uint8_t *)WEATHER_CACHE_OK,
                                     strlen(WEATHER_CACHE_OK), &cache) == ESP_OK);
    TEST_ASSERT(cache.provider == CORE_WEATHER_PROVIDER_TENCENT);
    TEST_ASSERT(cache.condition == CORE_WEATHER_COND_CLOUDY);
    TEST_ASSERT(cache.provider_condition_code == 101);
    TEST_ASSERT(cache.latitude == 31.2304 && cache.longitude == 121.4737);
    TEST_ASSERT(strcmp(cache.location_name, "测试市") == 0);
    TEST_ASSERT(cache.fetched_at == 1767225600 && cache.valid_until == 1767227400);
    TEST_ASSERT(cache.has_temp_min && cache.temp_min_c == 18.0f);
    TEST_ASSERT(cache.has_humidity && cache.humidity_pct == 65);
    TEST_ASSERT(cache.has_wind_direction && cache.wind_direction_deg == 90);

    uint8_t out[CORE_WEATHER_CACHE_MAX];
    size_t len = 0;
    TEST_ASSERT(weather_cache_encode(&cache, out, sizeof out, &len) == ESP_OK);
    TEST_ASSERT(len > 0 && len <= CORE_STORAGE_WEATHER_CACHE_MAX);
    TEST_ASSERT(weather_cache_validate(out, len, NULL) == ESP_OK);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(out, len, &decoded) == ESP_OK);
    TEST_ASSERT(decoded.provider == cache.provider
                && decoded.condition == cache.condition
                && strcmp(decoded.location_name, cache.location_name) == 0);
    TEST_ASSERT(decoded.temperature_c == cache.temperature_c
                && decoded.temp_max_c == cache.temp_max_c);

    core_weather_cache_t minimal = {0};
    minimal.provider = CORE_WEATHER_PROVIDER_OPEN_METEO;
    minimal.condition = CORE_WEATHER_COND_CLEAR;
    minimal.provider_condition_code = -1;
    minimal.latitude = -1.0;
    minimal.longitude = 2.0;
    minimal.fetched_at = 10;
    minimal.valid_until = 20;
    minimal.temperature_c = 0.0f;
    TEST_ASSERT(weather_cache_encode(&minimal, out, sizeof out, &len) == ESP_OK);
    TEST_ASSERT(strstr((const char *)out, "\"humidity_pct\"") == NULL);
    TEST_ASSERT(strstr((const char *)out, "\"wind_direction_deg\"") == NULL);
    TEST_ASSERT(strstr((const char *)out, "\"provider_condition_code\":-1") != NULL);
    TEST_ASSERT(weather_cache_decode(out, len, &decoded) == ESP_OK);
    TEST_ASSERT(!decoded.has_humidity && !decoded.has_wind_direction
                && decoded.provider_condition_code == -1);

    const char *bad_version =
        "{\"format\":\"nomi.weather-cache\",\"format_version\":2}";
    TEST_ASSERT(weather_cache_decode((const uint8_t *)bad_version,
                                     strlen(bad_version), &cache)
                == ESP_ERR_NOMI_VALIDATION);
    const char *bad_condition =
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"provider\":\"tencent\",\"location\":{\"latitude\":0,\"longitude\":0},"
        "\"fetched_at\":1,\"valid_until\":2,\"condition\":\"bogus\","
        "\"provider_condition_code\":1,\"temperature_c\":1}";
    TEST_ASSERT(weather_cache_decode((const uint8_t *)bad_condition,
                                     strlen(bad_condition), &cache)
                == ESP_ERR_NOMI_VALIDATION);
    char long_name[512];
    (void)snprintf(long_name, sizeof long_name,
                   "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
                   "\"provider\":\"tencent\",\"location\":{\"latitude\":0,"
                   "\"longitude\":0,\"name\":\"");
    size_t base = strlen(long_name);
    memset(long_name + base, 'a', 64);
    (void)snprintf(long_name + base + 64, sizeof long_name - base - 64,
                   "\"},\"fetched_at\":1,\"valid_until\":2,"
                   "\"condition\":\"clear\",\"provider_condition_code\":1,"
                   "\"temperature_c\":1}");
    TEST_ASSERT(weather_cache_decode((const uint8_t *)long_name, strlen(long_name),
                                     &cache) == ESP_ERR_NOMI_VALIDATION);
    const char *deep_cache =
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"provider\":\"tencent\",\"location\":{\"latitude\":0,\"longitude\":0},"
        "\"fetched_at\":1,\"valid_until\":2,\"condition\":\"clear\","
        "\"provider_condition_code\":1,\"temperature_c\":1,"
        "\"extra\":[[[[[[[[[1]]]]]]]]]}";
    TEST_ASSERT(weather_cache_decode((const uint8_t *)deep_cache,
                                     strlen(deep_cache), &cache)
                == ESP_ERR_NOMI_VALIDATION);
    const char *bad_time =
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"provider\":\"tencent\",\"location\":{\"latitude\":0,\"longitude\":0},"
        "\"fetched_at\":9223372036854775808,"
        "\"valid_until\":9223372036854775808,\"condition\":\"clear\","
        "\"provider_condition_code\":1,\"temperature_c\":1}";
    TEST_ASSERT(weather_cache_decode((const uint8_t *)bad_time,
                                     strlen(bad_time), &cache)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

typedef struct {
    int calls;
    char url[256];
    char accept[64];
    uint32_t timeout_ms;
    size_t response_cap;
    const char *body;
    size_t body_len;
    int status;
    esp_err_t result;
} location_http_fake_t;

static esp_err_t location_http_get(void *ctx, core_net_http_get_t *io)
{
    location_http_fake_t *fake = ctx;
    fake->calls += 1;
    fake->timeout_ms = io->timeout_ms;
    fake->response_cap = io->response_cap;
    (void)snprintf(fake->url, sizeof fake->url, "%s",
                   io->url != NULL ? io->url : "");
    (void)snprintf(fake->accept, sizeof fake->accept, "%s",
                   io->accept != NULL ? io->accept : "");
    size_t copy_len = fake->body_len;
    if (copy_len > io->response_cap) {
        copy_len = io->response_cap;
    }
    if (copy_len > 0 && io->response_buf != NULL && fake->body != NULL) {
        memcpy(io->response_buf, fake->body, copy_len);
    }
    io->response_len = fake->body_len;
    io->http_status = fake->status;
    return fake->result;
}

static int test_weather_location_parse_and_fetch(void)
{
    TEST_ASSERT(strcmp(CORE_WEATHER_GEOIP_URL, "https://ipwho.is/?lang=zh-CN") == 0);
    TEST_ASSERT(CORE_WEATHER_GEOIP_RESPONSE_MAX == 2048);
    TEST_ASSERT(CORE_WEATHER_HTTP_TIMEOUT_MS == 8000);

    weather_location_t location = {0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)WEATHER_IP_GEOLOCATION_ZH,
                                       strlen(WEATHER_IP_GEOLOCATION_ZH),
                                       &location) == ESP_OK);
    TEST_ASSERT(location.latitude == 22.5455444
                && location.longitude == 114.0682947);
    TEST_ASSERT(strcmp(location.location_name, "深圳") == 0);

    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)WEATHER_IP_GEOLOCATION_REGION_ONLY,
                                       strlen(WEATHER_IP_GEOLOCATION_REGION_ONLY),
                                       &location) == ESP_OK);
    TEST_ASSERT(location.latitude == 23.1291 && location.longitude == 113.2644);
    TEST_ASSERT(strcmp(location.location_name, "广东省") == 0);

    const char *country_only =
        "{\"success\":true,\"latitude\":-33.8688,\"longitude\":151.2093,"
        "\"city\":\"\",\"region\":\"\",\"country\":\"Australia\"}";
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)country_only,
                                       strlen(country_only), &location) == ESP_OK);
    TEST_ASSERT(strcmp(location.location_name, "Australia") == 0);

    const char *no_name =
        "{\"success\":true,\"latitude\":0,\"longitude\":0,"
        "\"city\":null,\"region\":null,\"country\":null}";
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)no_name,
                                       strlen(no_name), &location) == ESP_OK);
    TEST_ASSERT(location.latitude == 0.0 && location.longitude == 0.0);
    TEST_ASSERT(location.location_name[0] == '\0');

    const char *invalid[] = {
        "{bad",
        "[]",
        "{}",
        "{\"success\":false,\"latitude\":22.5,\"longitude\":114.0}",
        "{\"latitude\":22.5,\"longitude\":114.0}",
        "{\"success\":\"true\",\"latitude\":22.5,\"longitude\":114.0}",
        WEATHER_IP_GEOLOCATION_SUCCESS_FALSE,
        WEATHER_IP_GEOLOCATION_BAD_COORDS,
        "{\"success\":true,\"longitude\":114.0}",
        "{\"success\":true,\"latitude\":22.5}",
        "{\"success\":true,\"latitude\":\"22.5\",\"longitude\":114.0}",
        "{\"success\":true,\"latitude\":22.5,\"longitude\":null}",
        "{\"success\":true,\"latitude\":-90.1,\"longitude\":0}",
        "{\"success\":true,\"latitude\":0,\"longitude\":180.1}",
        "{\"success\":true,\"latitude\":0,\"longitude\":-181}",
        "{\"success\":true,\"latitude\":1e999,\"longitude\":0}",
        "{\"success\":true,\"latitude\":0,\"longitude\":0,\"city\":123}",
        "{\"success\":true,\"latitude\":0,\"longitude\":0,\"region\":true}",
        "{\"success\":true,\"latitude\":0,\"longitude\":0,\"country\":[]}",
        ("{\"success\":true,\"latitude\":0,\"longitude\":0,"
         "\"extra\":[[[[[[[[[1]]]]]]]]]}"),
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        location = (weather_location_t){0};
        TEST_ASSERT(weather_location_parse((const uint8_t *)invalid[i],
                                           strlen(invalid[i]), &location)
                    == ESP_ERR_NOMI_VALIDATION);
    }
    TEST_ASSERT(weather_location_parse(NULL, 0, &location) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_location_parse((const uint8_t *)"{}", 2, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_location_parse((const uint8_t *)"{}", 0, &location)
                == ESP_ERR_NOMI_VALIDATION);

    char json[512];
    const char *chars22 =
        "中中中中中中中中中中中中中中中中中中中中中中";
    const char *chars21 =
        "中中中中中中中中中中中中中中中中中中中中中";
    TEST_ASSERT(strlen(chars22) == 66 && strlen(chars21) == 63);
    (void)snprintf(json, sizeof json,
                   "{\"success\":true,\"latitude\":1.5,\"longitude\":2.5,"
                   "\"city\":\"%s\"}", chars22);
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)json, strlen(json),
                                       &location) == ESP_OK);
    TEST_ASSERT(strlen(location.location_name) == 63);
    TEST_ASSERT(strcmp(location.location_name, chars21) == 0);

    char city[80];
    memset(city, 'a', 62);
    city[62] = '\0';
    strcat(city, "中");
    (void)snprintf(json, sizeof json,
                   "{\"success\":true,\"latitude\":1.5,\"longitude\":2.5,"
                   "\"city\":\"%s\"}", city);
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_parse((const uint8_t *)json, strlen(json),
                                       &location) == ESP_OK);
    TEST_ASSERT(strlen(location.location_name) == 62);
    TEST_ASSERT(location.location_name[61] == 'a'
                && location.location_name[62] == '\0');

    uint8_t response[CORE_WEATHER_GEOIP_RESPONSE_MAX + 16];
    location_http_fake_t fake = {0};
    fake.body = WEATHER_IP_GEOLOCATION_ZH;
    fake.body_len = strlen(WEATHER_IP_GEOLOCATION_ZH);
    fake.status = 200;
    fake.result = ESP_OK;
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) == ESP_OK);
    TEST_ASSERT(fake.calls == 1);
    TEST_ASSERT(strcmp(fake.url, CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(strcmp(fake.accept, "application/json") == 0);
    TEST_ASSERT(fake.timeout_ms == 8000);
    TEST_ASSERT(fake.response_cap == 2048);
    TEST_ASSERT(location.latitude == 22.5455444
                && location.longitude == 114.0682947);
    TEST_ASSERT(strcmp(location.location_name, "深圳") == 0);

    uint8_t tiny[16];
    fake = (location_http_fake_t){0};
    fake.body = WEATHER_IP_GEOLOCATION_ZH;
    fake.body_len = strlen(WEATHER_IP_GEOLOCATION_ZH);
    fake.status = 200;
    fake.result = ESP_OK;
    location = (weather_location_t){0};
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, tiny,
                                       sizeof tiny, &location) != ESP_OK);
    TEST_ASSERT(fake.calls == 1 && fake.response_cap == sizeof tiny);

    fake = (location_http_fake_t){0};
    fake.body = "";
    fake.body_len = 0;
    fake.status = 200;
    fake.result = ESP_OK;
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) != ESP_OK);

    fake = (location_http_fake_t){0};
    fake.body = WEATHER_IP_GEOLOCATION_ZH;
    fake.body_len = strlen(WEATHER_IP_GEOLOCATION_ZH);
    fake.status = 429;
    fake.result = ESP_OK;
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) != ESP_OK);

    fake.status = 200;
    fake.result = ESP_ERR_NOMI_TIMEOUT;
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) != ESP_OK);
    fake.result = ESP_ERR_NOMI_UNAVAILABLE;
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) != ESP_OK);

    fake = (location_http_fake_t){0};
    fake.body = WEATHER_IP_GEOLOCATION_SUCCESS_FALSE;
    fake.body_len = strlen(WEATHER_IP_GEOLOCATION_SUCCESS_FALSE);
    fake.status = 200;
    fake.result = ESP_OK;
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, &location) != ESP_OK);

    fake = (location_http_fake_t){0};
    TEST_ASSERT(weather_location_fetch(NULL, &fake, response, sizeof response,
                                       &location) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, NULL,
                                       sizeof response, &location)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response, 0,
                                       &location) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(weather_location_fetch(location_http_get, &fake, response,
                                       sizeof response, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake.calls == 0);
    return 0;
}

static int test_cache_auto_location_flag(void)
{
    core_weather_cache_t cache = {0};
    TEST_ASSERT(weather_cache_decode((const uint8_t *)WEATHER_CACHE_AUTO_OK,
                                     strlen(WEATHER_CACHE_AUTO_OK), &cache)
                == ESP_OK);
    TEST_ASSERT(cache.auto_location);
    TEST_ASSERT(cache.latitude == 31.2304 && cache.longitude == 121.4737);
    TEST_ASSERT(strcmp(cache.location_name, "上海") == 0);
    uint8_t out[CORE_WEATHER_CACHE_MAX];
    size_t len = 0;
    TEST_ASSERT(weather_cache_encode(&cache, out, sizeof out, &len) == ESP_OK);
    TEST_ASSERT(strstr((const char *)out, "\"auto_location\":true") != NULL);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(out, len, &decoded) == ESP_OK);
    TEST_ASSERT(decoded.auto_location);

    cache = (core_weather_cache_t){0};
    TEST_ASSERT(weather_cache_decode((const uint8_t *)WEATHER_CACHE_OK,
                                     strlen(WEATHER_CACHE_OK), &cache)
                == ESP_OK);
    TEST_ASSERT(!cache.auto_location);
    TEST_ASSERT(weather_cache_encode(&cache, out, sizeof out, &len) == ESP_OK);
    TEST_ASSERT(strstr((const char *)out, "auto_location") == NULL);

    const char *explicit_false =
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"auto_location\":false,\"provider\":\"open_meteo\","
        "\"location\":{\"latitude\":31.2304,\"longitude\":121.4737},"
        "\"fetched_at\":1767225600,\"valid_until\":1767227400,"
        "\"condition\":\"clear\",\"provider_condition_code\":0,"
        "\"temperature_c\":18.0}";
    cache = (core_weather_cache_t){0};
    TEST_ASSERT(weather_cache_decode((const uint8_t *)explicit_false,
                                     strlen(explicit_false), &cache) == ESP_OK);
    TEST_ASSERT(!cache.auto_location);
    TEST_ASSERT(weather_cache_encode(&cache, out, sizeof out, &len) == ESP_OK);
    TEST_ASSERT(strstr((const char *)out, "auto_location") == NULL);

    const char *wrong_types[] = {
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"auto_location\":\"true\",\"provider\":\"open_meteo\","
        "\"location\":{\"latitude\":31.2304,\"longitude\":121.4737},"
        "\"fetched_at\":1767225600,\"valid_until\":1767227400,"
        "\"condition\":\"clear\",\"provider_condition_code\":0,"
        "\"temperature_c\":18.0}",
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"auto_location\":1,\"provider\":\"open_meteo\","
        "\"location\":{\"latitude\":31.2304,\"longitude\":121.4737},"
        "\"fetched_at\":1767225600,\"valid_until\":1767227400,"
        "\"condition\":\"clear\",\"provider_condition_code\":0,"
        "\"temperature_c\":18.0}",
        "{\"format\":\"nomi.weather-cache\",\"format_version\":1,"
        "\"auto_location\":null,\"provider\":\"open_meteo\","
        "\"location\":{\"latitude\":31.2304,\"longitude\":121.4737},"
        "\"fetched_at\":1767225600,\"valid_until\":1767227400,"
        "\"condition\":\"clear\",\"provider_condition_code\":0,"
        "\"temperature_c\":18.0}",
    };
    for (size_t i = 0; i < sizeof wrong_types / sizeof wrong_types[0]; ++i) {
        cache = (core_weather_cache_t){0};
        TEST_ASSERT(weather_cache_decode((const uint8_t *)wrong_types[i],
                                         strlen(wrong_types[i]), &cache)
                    == ESP_ERR_NOMI_VALIDATION);
    }
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_condition_and_provider_strings",
         test_condition_and_provider_strings},
        {"test_wmo_and_tencent_description_mapping",
         test_wmo_and_tencent_description_mapping},
        {"test_open_meteo_parse", test_open_meteo_parse},
        {"test_tencent_parse", test_tencent_parse},
        {"test_geocode_parse", test_geocode_parse},
        {"test_cache_codec", test_cache_codec},
        {"test_weather_location_parse_and_fetch",
         test_weather_location_parse_and_fetch},
        {"test_cache_auto_location_flag", test_cache_auto_location_flag},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_weather_parse\n");
    return 0;
}
