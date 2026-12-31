#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/weather_internal.h"
#include "nomi/weather_provider.h"
#include "test_support.h"
#include "weather_fixtures.h"

typedef struct {
    int calls;
    char urls[4][513];
    char last_url[513];
    char last_accept[65];
    uint32_t last_timeout_ms;
    esp_err_t results[4];
    int statuses[4];
    const char *bodies[4];
    size_t body_lens[4];
} fake_http_t;

static esp_err_t fake_http_get(void *ctx, core_net_http_get_t *io)
{
    fake_http_t *fake = ctx;
    int index = fake->calls;
    if (index >= 4) {
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    fake->calls += 1;
    (void)snprintf(fake->last_url, sizeof fake->last_url, "%s", io->url);
    (void)snprintf(fake->urls[index], sizeof fake->urls[index], "%s", io->url);
    if (io->accept != NULL) {
        (void)snprintf(fake->last_accept, sizeof fake->last_accept, "%s",
                       io->accept);
    }
    fake->last_timeout_ms = io->timeout_ms;
    if (fake->results[index] != ESP_OK) {
        return fake->results[index];
    }
    size_t len = fake->body_lens[index];
    if (len > io->response_cap) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (len > 0) {
        memcpy(io->response_buf, fake->bodies[index], len);
    }
    io->response_len = len;
    io->http_status = fake->statuses[index];
    return ESP_OK;
}

static core_weather_settings_t make_settings(const char *name)
{
    core_weather_settings_t settings = {0};
    settings.enabled = true;
    settings.provider = WEATHER_PROVIDER_AUTO;
    settings.has_location = true;
    settings.latitude = 31.2304;
    settings.longitude = 121.4737;
    settings.refresh_minutes = 30;
    (void)snprintf(settings.location_name, sizeof settings.location_name, "%s",
                   name);
    return settings;
}

static void set_response(fake_http_t *fake, int index, const char *body,
                         int status)
{
    fake->bodies[index] = body;
    fake->body_lens[index] = body == NULL ? 0 : strlen(body);
    fake->statuses[index] = status;
    fake->results[index] = ESP_OK;
}

static int test_open_meteo_and_urls(void)
{
    fake_http_t fake = {0};
    set_response(&fake, 0, WEATHER_OPEN_METEO_OK, 200);
    core_weather_settings_t settings = make_settings("配置地名");
    weather_provider_result_t result = {0};
    uint8_t response[CORE_WEATHER_RESPONSE_MAX];
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 1);
    TEST_ASSERT(result.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(result.observation.condition == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(result.observation.temperature_c == 7.2f);
    TEST_ASSERT(strcmp(result.location_name, "配置地名") == 0);
    TEST_ASSERT(fake.last_timeout_ms == CORE_WEATHER_HTTP_TIMEOUT_MS);
    TEST_ASSERT(strcmp(fake.last_accept, "application/json") == 0);
    TEST_ASSERT(strstr(fake.last_url,
                       "https://api.open-meteo.com/v1/forecast?latitude=31.2304"
                       "&longitude=121.4737&current=temperature_2m,"
                       "relative_humidity_2m,weather_code,wind_speed_10m,"
                       "wind_direction_10m&daily=temperature_2m_max,"
                       "temperature_2m_min&forecast_days=1&timezone=auto")
                != NULL);
    char url[513];
    TEST_ASSERT(weather_provider_build_open_meteo_url(-1.25, -2.5, url,
                                                       sizeof url) == ESP_OK);
    TEST_ASSERT(strstr(url, "latitude=-1.2500&longitude=-2.5000") != NULL);
    TEST_ASSERT(weather_provider_build_open_meteo_url(31.2, 121.4, url, 40)
                != ESP_OK);
    return 0;
}

static int test_tencent_and_geocode_url(void)
{
    fake_http_t fake = {0};
    set_response(&fake, 0, WEATHER_GEOCODE_OK, 200);
    set_response(&fake, 1, WEATHER_TENCENT_OK, 200);
    core_weather_settings_t settings = make_settings("");
    weather_provider_result_t result = {0};
    uint8_t response[CORE_WEATHER_RESPONSE_MAX];
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_TENCENT, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 2);
    TEST_ASSERT(result.provider == CORE_WEATHER_PROVIDER_TENCENT);
    TEST_ASSERT(result.observation.condition == CORE_WEATHER_COND_OVERCAST);
    TEST_ASSERT(result.observation.provider_condition_code == 2);
    TEST_ASSERT(result.observation.wind_speed_kmh == 24.0f);
    TEST_ASSERT(strcmp(result.location_name, "测试市") == 0);
    TEST_ASSERT(strstr(fake.urls[0], "reverse-geocode-client?latitude=31.2304"
                                    "&longitude=121.4737&localityLanguage=zh")
                != NULL);
    TEST_ASSERT(strstr(fake.urls[1], "https://wis.qq.com/weather/common?"
                                    "source=pc&weather_type=observe%7C"
                                    "forecast_24h&province=%E6%B5%8B%E8%AF%95"
                                    "%E7%9C%81&city=%E6%B5%8B%E8%AF%95%E5%B8%82")
                != NULL);
    char url[513];
    TEST_ASSERT(weather_provider_build_tencent_url("测试省", "测试市", url,
                                                   sizeof url) == ESP_OK);
    TEST_ASSERT(strstr(url, "province=%E6%B5%8B%E8%AF%95%E7%9C%81") != NULL);
    char long_name[400];
    memset(long_name, 'a', sizeof long_name - 1);
    long_name[sizeof long_name - 1] = '\0';
    TEST_ASSERT(weather_provider_build_tencent_url(long_name, long_name, url,
                                                   sizeof url) != ESP_OK);
    return 0;
}

static int test_auto_fallback_and_forced_provider(void)
{
    fake_http_t fake = {0};
    set_response(&fake, 0, WEATHER_GEOCODE_OK, 200);
    set_response(&fake, 1, WEATHER_TENCENT_OK, 200);
    core_weather_settings_t settings = make_settings("");
    weather_provider_result_t result = {0};
    uint8_t response[CORE_WEATHER_RESPONSE_MAX];
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_AUTO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 2
                && result.provider == CORE_WEATHER_PROVIDER_TENCENT);

    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, NULL, 500);
    set_response(&fake, 1, WEATHER_OPEN_METEO_OK, 200);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_AUTO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 2
                && result.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(strstr(fake.urls[1], "api.open-meteo.com") != NULL);

    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, WEATHER_GEOCODE_OK, 200);
    set_response(&fake, 1, "{bad json", 200);
    set_response(&fake, 2, WEATHER_OPEN_METEO_OK, 200);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_AUTO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 3
                && result.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);

    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, WEATHER_OPEN_METEO_OK, 200);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result) == ESP_OK);
    TEST_ASSERT(fake.calls == 1);

    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, WEATHER_GEOCODE_OK, 200);
    set_response(&fake, 1, NULL, 500);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_TENCENT, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result)
                == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(fake.calls == 2);
    TEST_ASSERT(weather_provider_fetch((weather_provider_setting_t)99, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result)
                == ESP_ERR_NOMI_UNSUPPORTED);
    return 0;
}

static int test_error_mapping_and_capacity(void)
{
    fake_http_t fake = {0};
    set_response(&fake, 0, WEATHER_OPEN_METEO_OK, 200);
    core_weather_settings_t settings = make_settings("配置地名");
    weather_provider_result_t result = {0};
    uint8_t response[CORE_WEATHER_RESPONSE_MAX];
    fake.results[0] = ESP_ERR_NOMI_TIMEOUT;
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result)
                == ESP_ERR_NOMI_TIMEOUT);
    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, WEATHER_OPEN_METEO_OK, 500);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, &settings,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result)
                == ESP_ERR_NOMI_UNAVAILABLE);
    memset(&fake, 0, sizeof fake);
    set_response(&fake, 0, WEATHER_OPEN_METEO_OK, 200);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, &settings,
                                       fake_http_get, &fake, response, 8,
                                       &result) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO, NULL,
                                       fake_http_get, &fake, response,
                                       sizeof response, &result)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_open_meteo_and_urls", test_open_meteo_and_urls},
        {"test_tencent_and_geocode_url", test_tencent_and_geocode_url},
        {"test_auto_fallback_and_forced_provider",
         test_auto_fallback_and_forced_provider},
        {"test_error_mapping_and_capacity", test_error_mapping_and_capacity},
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
    printf("OK: test_core_weather_provider\n");
    return 0;
}
