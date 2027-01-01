#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_nvs_backend.h"
#include "fake_storage_backend.h"
#include "fake_weather_port.h"
#include "nomi/config_internal.h"
#include "nomi/weather_config.h"
#include "nomi/weather_internal.h"
#include "test_support.h"
#include "weather_fixtures.h"

static fake_nvs_backend_t nvs;
static fake_storage_backend_t storage;
static fake_weather_port_t fake;

static int configure_core(void)
{
    fake_nvs_init(&nvs);
    fake_storage_init(&storage);
    core_config_config_t config = {.nvs = &nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static int configure_weather(void)
{
    core_weather_service_shutdown();
    core_weather_config_unbind();
    fake_weather_port_init(&fake);
    return core_weather_service_init(&fake.port) == ESP_OK ? 0 : 1;
}

static int patch_values(const core_config_value_t *values, size_t count)
{
    core_config_patch_result_t result = {0};
    return core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, values, count, &result) == ESP_OK
               ? 0
               : 1;
}

static int test_bind_requires_config(void)
{
    TEST_ASSERT(configure_weather() == 0);
    TEST_ASSERT(core_weather_config_bind() == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_bind_defaults_patch_and_location_clear(void)
{
    TEST_ASSERT(configure_core() == 0);
    core_config_value_t location[] = {
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = 31.2304},
        {.id = "weather_longitude", .type = CORE_CFG_TYPE_NUMBER, .n = 121.4737},
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING,
         .s = "测试市"},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 30},
    };
    TEST_ASSERT(patch_values(location, 4) == 0);
    TEST_ASSERT(configure_weather() == 0);
    memcpy(fake.cache_buf, WEATHER_CACHE_OK, strlen(WEATHER_CACHE_OK));
    fake.cache_len = strlen(WEATHER_CACHE_OK);
    fake.cache_present = true;
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.network_ready = false;
    TEST_ASSERT(core_weather_config_bind() == ESP_OK);
    core_weather_settings_t settings = {0};
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.enabled && settings.provider == WEATHER_PROVIDER_AUTO);
    TEST_ASSERT(settings.has_location && settings.latitude == 31.2304
                && settings.longitude == 121.4737);
    TEST_ASSERT(strcmp(settings.location_name, "测试市") == 0);
    TEST_ASSERT(settings.refresh_minutes == 30);

    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);

    core_config_value_t change[] = {
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = 30.0},
        {.id = "weather_provider", .type = CORE_CFG_TYPE_ENUM, .s = "tencent"},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
    };
    TEST_ASSERT(patch_values(change, 4) == 0);
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(!settings.enabled && settings.provider == WEATHER_PROVIDER_TENCENT
                && settings.latitude == 30.0 && settings.refresh_minutes == 60);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);

    core_weather_config_unbind();
    core_config_value_t after[] = {
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 90},
    };
    TEST_ASSERT(patch_values(after, 1) == 0);
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.refresh_minutes == 60);
    TEST_ASSERT(core_weather_config_bind() == ESP_OK);
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.refresh_minutes == 90);
    core_weather_config_unbind();
    return 0;
}

static int test_location_name_utf8_truncation(void)
{
    TEST_ASSERT(configure_core() == 0);
    char long_name[65] = {0};
    const char *unit = "\xC3\xA9";
    for (int i = 0; i < 32; ++i) {
        memcpy(long_name + i * 2, unit, 2);
    }
    core_config_value_t values[] = {
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING,
         .s = long_name},
    };
    TEST_ASSERT(patch_values(values, 1) == 0);
    TEST_ASSERT(configure_weather() == 0);
    TEST_ASSERT(core_weather_config_bind() == ESP_OK);
    core_weather_settings_t settings = {0};
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(strlen(settings.location_name) == 62);
    TEST_ASSERT(memcmp(settings.location_name, long_name, 62) == 0);
    core_weather_config_unbind();
    return 0;
}

static int test_location_mode_default_patch_and_legacy(void)
{
    TEST_ASSERT(configure_core() == 0);
    TEST_ASSERT(configure_weather() == 0);
    TEST_ASSERT(core_weather_config_bind() == ESP_OK);
    core_weather_settings_t settings = {0};
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.location_mode == WEATHER_LOCATION_AUTO_IP);
    TEST_ASSERT(!settings.has_location);
    TEST_ASSERT(settings.location_name[0] == '\0');

    core_config_value_t values[] = {
        {.id = "weather_location_mode", .type = CORE_CFG_TYPE_ENUM, .s = "manual"},
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = 31.2304},
        {.id = "weather_longitude", .type = CORE_CFG_TYPE_NUMBER, .n = 121.4737},
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "上海"},
    };
    TEST_ASSERT(patch_values(values, 4) == 0);
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.location_mode == WEATHER_LOCATION_MANUAL);
    TEST_ASSERT(settings.has_location && settings.latitude == 31.2304
                && settings.longitude == 121.4737);
    TEST_ASSERT(strcmp(settings.location_name, "上海") == 0);

    core_config_value_t auto_ip = {.id = "weather_location_mode",
                                   .type = CORE_CFG_TYPE_ENUM, .s = "auto_ip"};
    TEST_ASSERT(patch_values(&auto_ip, 1) == 0);
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.location_mode == WEATHER_LOCATION_AUTO_IP);
    TEST_ASSERT(settings.has_location && settings.latitude == 31.2304
                && settings.longitude == 121.4737);
    core_weather_config_unbind();

    fake_nvs_init(&nvs);
    fake_storage_init(&storage);
    const char *legacy =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":3,\"values\":{\"weather_latitude\":31.2304,"
        "\"weather_longitude\":121.4737,\"weather_location_name\":\"上海\"}}";
    TEST_ASSERT(fake_nvs_seed(&nvs, "nomi_cfg", "core", legacy, strlen(legacy)));
    core_config_config_t config = {.nvs = &nvs.backend};
    TEST_ASSERT(core_config_configure(&config) == ESP_OK);
    TEST_ASSERT(configure_weather() == 0);
    TEST_ASSERT(core_weather_config_bind() == ESP_OK);
    settings = (core_weather_settings_t){0};
    core_weather_service_get_settings(&settings);
    TEST_ASSERT(settings.location_mode == WEATHER_LOCATION_AUTO_IP);
    TEST_ASSERT(settings.has_location && settings.latitude == 31.2304
                && settings.longitude == 121.4737);
    TEST_ASSERT(strcmp(settings.location_name, "上海") == 0);
    core_weather_config_unbind();
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_bind_requires_config", test_bind_requires_config},
        {"test_bind_defaults_patch_and_location_clear",
         test_bind_defaults_patch_and_location_clear},
        {"test_location_name_utf8_truncation",
         test_location_name_utf8_truncation},
        {"test_location_mode_default_patch_and_legacy",
         test_location_mode_default_patch_and_legacy},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    core_weather_config_unbind();
    core_weather_service_shutdown();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_weather_config\n");
    return 0;
}
