#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_FREE_BYTES (3u * 1024u * 1024u)

static fake_storage_backend_t fake;
static uint8_t work_buf[CORE_STORAGE_APP_FILE_MAX];
static uint8_t weather_buf[CORE_STORAGE_WEATHER_CACHE_MAX];

static bool always_registered(const char *app_id, void *ctx)
{
    (void)app_id;
    (void)ctx;
    return true;
}

static esp_err_t accept_any(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)len;
    (void)ctx;
    return ESP_OK;
}

static esp_err_t only_ok(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    return len == 2 && memcmp(data, "ok", 2) == 0 ? ESP_OK
                                                   : ESP_ERR_NOMI_VALIDATION;
}

static int fixture_reset(void)
{
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, TEST_FREE_BYTES);
    core_storage_config_t config = {0};
    config.backend = &fake.backend;
    config.work_buf = work_buf;
    config.work_buf_size = sizeof work_buf;
    config.app_registered = always_registered;
    return core_storage_configure(&config) == ESP_OK ? 0 : 1;
}

static int test_requires_storage_and_validates_args(void)
{
    size_t len = sizeof weather_buf;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_weather_cache_write("x", 1, accept_any, NULL)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_weather_cache_load(NULL, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, NULL,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, NULL, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_ERR_NOMI_NOT_FOUND);
    uint8_t big[CORE_STORAGE_WEATHER_CACHE_MAX + 1u];
    memset(big, 'b', sizeof big);
    TEST_ASSERT(core_storage_weather_cache_write(big, sizeof big, accept_any,
                                                 NULL)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(core_storage_weather_cache_write(NULL, 1, accept_any, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_write("x", 1, NULL, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_weather_cache_write("x", 1, accept_any, NULL)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "x", 1));
    TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/weather") == 0);
    return 0;
}

static int test_round_trip_uses_dedicated_verify_buffer(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(work_buf, 0xA5, sizeof work_buf);
    TEST_ASSERT(core_storage_weather_cache_write("hello", 5, accept_any, NULL)
                == ESP_OK);
    for (size_t i = 0; i < sizeof work_buf; ++i) {
        TEST_ASSERT(work_buf[i] == 0xA5);
    }
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_OK);
    TEST_ASSERT(len == 5 && source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(memcmp(weather_buf, "hello", 5) == 0);
    return 0;
}

static int test_limits_space_and_failed_writes(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_weather_cache_write("abc", 3, accept_any, NULL)
                == ESP_OK);
    fake_storage_set_free_space(&fake,
                                CORE_STORAGE_DATA_RESERVE_BYTES + 1u);
    TEST_ASSERT(core_storage_weather_cache_write("xy", 2, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "abc", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/weather/cache.json.tmp"));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_weather_cache_write("abc", 3, accept_any, NULL)
                == ESP_OK);
    fake_storage_corrupt_next_write(&fake);
    TEST_ASSERT(core_storage_weather_cache_write("xy", 2, accept_any, NULL)
                != ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "abc", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/weather/cache.json.tmp"));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_weather_cache_write("abc", 3, accept_any, NULL)
                == ESP_OK);
    fake_storage_truncate_next_write(&fake, 1);
    TEST_ASSERT(core_storage_weather_cache_write("xy", 2, accept_any, NULL)
                != ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "abc", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/weather/cache.json.tmp"));
    return 0;
}

static int test_max_size_button_round_trip(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(weather_buf, 'z', sizeof weather_buf);
    TEST_ASSERT(core_storage_weather_cache_write(weather_buf,
                                                 sizeof weather_buf, accept_any,
                                                 NULL)
                == ESP_OK);
    uint8_t out[CORE_STORAGE_WEATHER_CACHE_MAX];
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, out, sizeof out,
                                                &len, &source)
                == ESP_OK);
    TEST_ASSERT(len == sizeof out && source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(memcmp(out, weather_buf, sizeof out) == 0);
    return 0;
}

static int test_recovery_sources_and_corrupt_rename(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/weather/cache.json.tmp", "tmp", 3));
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_OK);
    TEST_ASSERT(len == 3 && source == CORE_STORAGE_RECOVERY_SOURCE_TMP);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "tmp", 3));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/weather/cache.json.bak", "bak", 3));
    TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_OK);
    TEST_ASSERT(len == 3 && source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "bak", 3));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/weather/cache.json", "bad", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/weather/cache.json.bak", "ok", 2));
    TEST_ASSERT(core_storage_weather_cache_load(only_ok, NULL, weather_buf,
                                                sizeof weather_buf, &len,
                                                &source)
                == ESP_OK);
    TEST_ASSERT(len == 2 && source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "ok", 2));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json.corrupt",
                                   "bad", 3));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_requires_storage_and_validates_args",
         test_requires_storage_and_validates_args},
        {"test_round_trip_uses_dedicated_verify_buffer",
         test_round_trip_uses_dedicated_verify_buffer},
        {"test_limits_space_and_failed_writes",
         test_limits_space_and_failed_writes},
        {"test_max_size_button_round_trip",
         test_max_size_button_round_trip},
        {"test_recovery_sources_and_corrupt_rename",
         test_recovery_sources_and_corrupt_rename},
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
    printf("OK: test_core_storage_weather_cache\n");
    return 0;
}
