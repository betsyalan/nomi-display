#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "config_fixtures.h"
#include "fake_nvs_backend.h"
#include "nomi/config_internal.h"
#include "nomi/config_json.h"
#include "test_support.h"

#define TEST_BLOB_CAP (CORE_CONFIG_CORE_BLOB_MAX + 1u)

static fake_nvs_backend_t nvs;

typedef struct {
    int count;
    int order;
    const char *app_id;
} listener_record_t;

static int order_counter;

static void record_listener_a(const char *app_id, void *ctx)
{
    listener_record_t *record = ctx;
    record->count += 1;
    record->order = ++order_counter;
    record->app_id = app_id;
}

static void record_listener_b(const char *app_id, void *ctx)
{
    listener_record_t *record = ctx;
    record->count += 1;
    record->order = ++order_counter;
    record->app_id = app_id;
}

static int configure_current(void)
{
    core_config_config_t config = {.nvs = &nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static int fixture_reset(void)
{
    fake_nvs_init(&nvs);
    return configure_current();
}

static int fixture_reload_keeping_nvs(void)
{
    return configure_current();
}

static int fixture_seed_and_configure(const char *blob)
{
    fake_nvs_init(&nvs);
    if (blob != NULL && !fake_nvs_seed(&nvs, "nomi_cfg", "core", blob, strlen(blob))) {
        return 1;
    }
    return configure_current();
}

static bool read_core_blob(char *out, size_t capacity)
{
    size_t len = capacity;
    if (!fake_nvs_read(&nvs, "nomi_cfg", "core", (uint8_t *)out, &len) || len >= capacity) {
        return false;
    }
    out[len] = '\0';
    return true;
}

static int test_not_ready_configure_and_default_getters(void)
{
    bool b = false;
    int32_t i = 0;
    double n = 0.0;
    uint32_t generation = 1;
    char buf[64];
    size_t len = sizeof buf;
    core_config_patch_result_t result = {0};
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", &b)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_NOT_READY);
    core_config_config_t bad = {0};
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    fake_nvs_init(&nvs);
    core_storage_nvs_backend_t broken = nvs.backend;
    broken.get_blob = NULL;
    bad.nvs = &broken;
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    broken = nvs.backend;
    broken.set_blob = NULL;
    bad.nvs = &broken;
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    broken = nvs.backend;
    broken.commit = NULL;
    bad.nvs = &broken;
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", &b) == ESP_OK && b == true);
    TEST_ASSERT(core_config_get_core_int("weather_refresh_minutes", &i) == ESP_OK
                && i == 30);
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0 && len == 6);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_bool("language", &b) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_core_bool("unknown", &b) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK
                && generation == 0);
    size_t schema_count = 0;
    const core_config_setting_t *schema = core_config_core_schema(&schema_count);
    TEST_ASSERT(schema != NULL && schema_count == 9);
    TEST_ASSERT(core_config_validate_settings(schema, schema_count, 32, false) == ESP_OK);
    return 0;
}

static int test_configure_invalid_preserves_previous(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result) == ESP_OK);
    fake_nvs_init(&nvs);
    core_storage_nvs_backend_t broken = nvs.backend;
    broken.get_blob = NULL;
    core_config_config_t bad = {.nvs = &broken};
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_configure(NULL) == ESP_ERR_NOMI_VALIDATION);
    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 1);
    return 0;
}

static int test_core_patch_persists_generation_and_notifies(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    listener_record_t record_a = {0};
    listener_record_t record_b = {0};
    order_counter = 0;
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record_a) == ESP_OK);
    TEST_ASSERT(core_config_add_listener(record_listener_b, &record_b) == ESP_OK);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == 1);
    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    char blob[TEST_BLOB_CAP];
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "\"generation\":1") != NULL);
    TEST_ASSERT(strstr(blob, "\"language\":\"en-US\"") != NULL);
    TEST_ASSERT(record_a.count == 1 && record_a.app_id == NULL);
    TEST_ASSERT(record_b.count == 1 && record_b.app_id == NULL);
    TEST_ASSERT(record_a.order == 1 && record_b.order == 2);
    TEST_ASSERT(fixture_reload_keeping_nvs() == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 1);
    core_config_value_t timezone = {.id = "timezone", .type = CORE_CFG_TYPE_ENUM,
                                    .s = "UTC"};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &timezone, 1, &result) == ESP_OK);
    TEST_ASSERT(record_a.count == 1 && record_b.count == 1);
    return 0;
}

static int test_core_patch_rejects_invalid_values(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    listener_record_t record = {0};
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record) == ESP_OK);
    char long_text[66];
    memset(long_text, 'a', 65);
    long_text[65] = '\0';
    const core_config_value_t bad[] = {
        {.id = "unknown", .type = CORE_CFG_TYPE_BOOL, .b = true},
        {.id = "language", .type = CORE_CFG_TYPE_BOOL, .b = true},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 5},
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = long_text},
        {.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "fr-FR"},
        {.id = NULL, .type = CORE_CFG_TYPE_BOOL, .b = true},
    };
    core_config_patch_result_t result = {0};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        TEST_ASSERT(core_config_core_patch(1, false, 0, &bad[i], 1, &result)
                    == ESP_ERR_NOMI_VALIDATION);
        TEST_ASSERT(result.generation == 0 && result.schema_version == 1);
        uint32_t generation = 1;
        TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK
                    && generation == 0);
        TEST_ASSERT(fake_nvs_absent(&nvs, "nomi_cfg", "core"));
        TEST_ASSERT(record.count == 0);
    }
    core_config_value_t duplicate[2] = {
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = true},
    };
    TEST_ASSERT(core_config_core_patch(1, false, 0, duplicate, 2, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t good = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                .s = "en-US"};
    TEST_ASSERT(core_config_core_patch(1, false, 0, NULL, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &good, 1, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_core_patch(2, false, 0, &good, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 0 && result.schema_version == 1);
    TEST_ASSERT(core_config_core_patch(1, true, 1, &good, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == 0);
    TEST_ASSERT(core_config_core_patch(1, false, 0, NULL, 0, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 0 && result.schema_version == 1);
    TEST_ASSERT(core_config_core_patch(1, true, 1, NULL, 0, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(core_config_core_patch(2, false, 0, NULL, 0, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_absent(&nvs, "nomi_cfg", "core"));
    TEST_ASSERT(record.count == 0);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &good, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1);
    TEST_ASSERT(core_config_core_patch(1, true, 0, &good, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == 1);
    TEST_ASSERT(core_config_core_patch(1, true, 1, &good, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 2);
    return 0;
}

static int test_core_patch_persistence_failures(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    listener_record_t record = {0};
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record) == ESP_OK);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_STORAGE_FULL);
    nvs.fail_set = ESP_OK;
    char buf[16];
    size_t len = sizeof buf;
    uint32_t generation = 1;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    TEST_ASSERT(record.count == 0);
    nvs.fail_commit = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_STORAGE_IO);
    nvs.fail_commit = ESP_OK;
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    TEST_ASSERT(record.count == 0);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && record.count == 1);
    return 0;
}

static int test_core_pair_reset_and_incomplete_load(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    core_config_value_t latitude = {.id = "weather_latitude",
                                    .type = CORE_CFG_TYPE_NUMBER, .n = 31.2};
    core_config_value_t longitude = {.id = "weather_longitude",
                                     .type = CORE_CFG_TYPE_NUMBER, .n = 121.5};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &latitude, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t pair[2] = {latitude, longitude};
    TEST_ASSERT(core_config_core_patch(1, false, 0, pair, 2, &result) == ESP_OK);
    double n = 0.0;
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n) == ESP_OK && n == 31.2);
    core_config_value_t reset_lon = {.id = "weather_longitude",
                                     .type = CORE_CFG_TYPE_NUMBER,
                                     .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &reset_lon, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t reset_pair[2] = {
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER,
         .reset_to_default = true},
        {.id = "weather_longitude", .type = CORE_CFG_TYPE_NUMBER,
         .reset_to_default = true},
    };
    TEST_ASSERT(core_config_core_patch(1, false, 0, reset_pair, 2, &result) == ESP_OK);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    char blob[TEST_BLOB_CAP];
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "weather_latitude") == NULL);
    core_config_value_t language = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                    .s = "en-US"};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &language, 1, &result) == ESP_OK);
    core_config_value_t reset_language = {.id = "language",
                                          .type = CORE_CFG_TYPE_ENUM,
                                          .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &reset_language, 1, &result)
                == ESP_OK);
    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);

    const char *incomplete =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":2,\"values\":{\"weather_latitude\":31.2}}";
    TEST_ASSERT(fixture_seed_and_configure(incomplete) == 0);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_core_patch(1, false, 0, pair, 2, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 3);
    return 0;
}

static int test_core_load_read_only_corrupt_and_errors(void)
{
    char buf[16];
    size_t len = sizeof buf;
    uint32_t generation = 0;
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    const char *higher_schema =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":2,"
        "\"generation\":7,\"values\":{\"language\":\"en-US\","
        "\"weather_refresh_minutes\":60}}";
    TEST_ASSERT(fixture_seed_and_configure(higher_schema) == 0);
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    int32_t i = 0;
    TEST_ASSERT(core_config_get_core_int("weather_refresh_minutes", &i) == ESP_OK
                && i == 60);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 7);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 7 && result.schema_version == 1);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", higher_schema,
                               strlen(higher_schema)));

    const char *higher_format =
        "{\"format\":\"nomi.core-config\",\"format_version\":2,\"schema_version\":1,"
        "\"generation\":8,\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(fixture_seed_and_configure(higher_format) == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", higher_format,
                               strlen(higher_format)));

    TEST_ASSERT(fixture_seed_and_configure("{bad") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    generation = 1;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1);

    const char *wrong_format =
        "{\"format\":\"nomi.other\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":2,\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(fixture_seed_and_configure(wrong_format) == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);

    fake_nvs_init(&nvs);
    fake_nvs_seed(&nvs, "nomi_cfg", "core", higher_format, strlen(higher_format));
    nvs.fail_get = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(configure_current() == 0);
    nvs.fail_get = ESP_OK;
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    generation = 1;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    nvs.fail_get = ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    TEST_ASSERT(configure_current() == 0);
    nvs.fail_get = ESP_OK;
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    return 0;
}

static int test_core_getter_buffers_and_optional(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    char buf[64];
    memset(buf, 0xEE, sizeof buf);
    size_t len = 4;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 6);
    for (size_t j = 0; j < sizeof buf; ++j) {
        TEST_ASSERT((unsigned char)buf[j] == 0xEE);
    }
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(len == 6 && strcmp(buf, "zh-CN") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(len == 6 && strcmp(buf, "zh-CN") == 0);
    TEST_ASSERT(core_config_get_core_enum("language", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_core_enum("language", buf, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    double n = 0.0;
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    core_config_value_t location = {.id = "weather_location_name",
                                    .type = CORE_CFG_TYPE_STRING, .s = "上海"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &location, 1, &result) == ESP_OK);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_string("weather_location_name", buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 7 && strcmp(buf, "上海") == 0);
    core_config_value_t reset_location = {.id = "weather_location_name",
                                          .type = CORE_CFG_TYPE_STRING,
                                          .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &reset_location, 1, &result)
                == ESP_OK);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_string("weather_location_name", buf, &len)
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_core_generation_overflow(void)
{
    const char *max_generation =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":4294967295,\"values\":{\"language\":\"zh-CN\"}}";
    TEST_ASSERT(fixture_seed_and_configure(max_generation) == 0);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == UINT32_MAX && result.schema_version == 1);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", max_generation,
                               strlen(max_generation)));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_not_ready_configure_and_default_getters",
         test_not_ready_configure_and_default_getters},
        {"test_configure_invalid_preserves_previous",
         test_configure_invalid_preserves_previous},
        {"test_core_patch_persists_generation_and_notifies",
         test_core_patch_persists_generation_and_notifies},
        {"test_core_patch_rejects_invalid_values",
         test_core_patch_rejects_invalid_values},
        {"test_core_patch_persistence_failures",
         test_core_patch_persistence_failures},
        {"test_core_pair_reset_and_incomplete_load",
         test_core_pair_reset_and_incomplete_load},
        {"test_core_load_read_only_corrupt_and_errors",
         test_core_load_read_only_corrupt_and_errors},
        {"test_core_getter_buffers_and_optional",
         test_core_getter_buffers_and_optional},
        {"test_core_generation_overflow", test_core_generation_overflow},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_config_engine\n");
    return 0;
}
