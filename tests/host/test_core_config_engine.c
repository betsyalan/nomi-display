#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "config_fixtures.h"
#include "fake_nvs_backend.h"
#include "fake_storage_backend.h"
#include "nomi/config_internal.h"
#include "nomi/config_json.h"
#include "test_support.h"

#define TEST_BLOB_CAP (CORE_CONFIG_CORE_BLOB_MAX + 1u)

static fake_nvs_backend_t nvs;
static fake_storage_backend_t fake;
static uint8_t storage_work_buf[CORE_STORAGE_APP_FILE_MAX];
static uint8_t file_snapshot[CORE_CONFIG_APP_FILE_MAX];
static size_t file_snapshot_len;

static bool always_registered(const char *app_id, void *ctx)
{
    (void)app_id;
    (void)ctx;
    return true;
}

static int configure_storage(void)
{
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, 3u * 1024u * 1024u);
    core_storage_config_t config = {0};
    config.backend = &fake.backend;
    config.work_buf = storage_work_buf;
    config.work_buf_size = sizeof storage_work_buf;
    config.app_registered = always_registered;
    return core_storage_configure(&config) == ESP_OK ? 0 : 1;
}

static core_config_setting_t app_settings[5];

static void make_app_settings(void)
{
    app_settings[0] = fixture_bool_setting();
    app_settings[1] = fixture_int_setting();
    app_settings[2] = fixture_number_setting();
    app_settings[3] = fixture_string_setting();
    app_settings[4] = fixture_enum_setting();
}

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
    if (configure_storage() != 0) {
        return 1;
    }
    return configure_current();
}

static int fixture_reload_keeping_nvs(void)
{
    return configure_current();
}

static int fixture_seed_and_configure(const char *blob)
{
    fake_nvs_init(&nvs);
    if (configure_storage() != 0) {
        return 1;
    }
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

static bool snapshot_config_file(const char *path)
{
    fake_storage_file_t *file = fake_storage_find(&fake, path);
    if (file == NULL || file->size > sizeof file_snapshot) {
        return false;
    }
    memcpy(file_snapshot, file->data, file->size);
    file_snapshot_len = file->size;
    return true;
}

static bool config_file_matches_snapshot(const char *path)
{
    return fake_storage_equal(&fake, path, file_snapshot, file_snapshot_len);
}

static cJSON *parse_config_file(const char *path)
{
    fake_storage_file_t *file = fake_storage_find(&fake, path);
    if (file == NULL) {
        return NULL;
    }
    return cJSON_ParseWithLength((const char *)file->data, file->size);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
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

    fake_nvs_init(&nvs);
    TEST_ASSERT(configure_current() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_config_get_app_bool("today", "weather_enabled", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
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
    TEST_ASSERT(schema != NULL && schema_count == 12);
    TEST_ASSERT(core_config_validate_settings(schema, schema_count, 32, false) == ESP_OK);
    return 0;
}

static int test_configure_invalid_preserves_previous(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result) == ESP_OK);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &timezone, 1, &result) == ESP_OK);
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
        TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &bad[i], 1, &result)
                    == ESP_ERR_NOMI_VALIDATION);
        TEST_ASSERT(result.generation == 0 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, duplicate, 2, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t good = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                .s = "en-US"};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, NULL, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &good, 1, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION + 1u, false, 0, &good, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 0 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, true, 1, &good, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, NULL, 0, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 0 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, true, 1, NULL, 0, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION + 1u, false, 0, NULL, 0, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_absent(&nvs, "nomi_cfg", "core"));
    TEST_ASSERT(record.count == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &good, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, true, 0, &good, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == 1);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, true, 1, &good, 1, &result) == ESP_OK);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_STORAGE_IO);
    nvs.fail_commit = ESP_OK;
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    TEST_ASSERT(record.count == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result) == ESP_OK);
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &latitude, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t pair[2] = {latitude, longitude};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, pair, 2, &result) == ESP_OK);
    double n = 0.0;
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n) == ESP_OK && n == 31.2);
    core_config_value_t reset_lon = {.id = "weather_longitude",
                                     .type = CORE_CFG_TYPE_NUMBER,
                                     .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &reset_lon, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_value_t reset_pair[2] = {
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER,
         .reset_to_default = true},
        {.id = "weather_longitude", .type = CORE_CFG_TYPE_NUMBER,
         .reset_to_default = true},
    };
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, reset_pair, 2, &result) == ESP_OK);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    char blob[TEST_BLOB_CAP];
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "weather_latitude") == NULL);
    core_config_value_t language = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                    .s = "en-US"};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &language, 1, &result) == ESP_OK);
    core_config_value_t reset_language = {.id = "language",
                                          .type = CORE_CFG_TYPE_ENUM,
                                          .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &reset_language, 1, &result)
                == ESP_OK);
    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);

    const char *incomplete =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":2,"
        "\"generation\":2,\"values\":{\"weather_latitude\":31.2}}";
    TEST_ASSERT(fixture_seed_and_configure(incomplete) == 0);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, pair, 2, &result) == ESP_OK);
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
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":4,"
        "\"generation\":7,\"values\":{\"language\":\"en-US\","
        "\"weather_refresh_minutes\":60}}";
    TEST_ASSERT(fixture_seed_and_configure(higher_schema) == 0);
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    int32_t i = 0;
    TEST_ASSERT(core_config_get_core_int("weather_refresh_minutes", &i) == ESP_OK
                && i == 60);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 7);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 7 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", higher_schema,
                               strlen(higher_schema)));

    const char *higher_format =
        "{\"format\":\"nomi.core-config\",\"format_version\":2,\"schema_version\":2,"
        "\"generation\":8,\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(fixture_seed_and_configure(higher_format) == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", higher_format,
                               strlen(higher_format)));

    TEST_ASSERT(fixture_seed_and_configure("{bad") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0);
    generation = 1;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1);

    const char *wrong_format =
        "{\"format\":\"nomi.other\",\"format_version\":1,\"schema_version\":2,"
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
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &location, 1, &result) == ESP_OK);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_string("weather_location_name", buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 7 && strcmp(buf, "上海") == 0);
    core_config_value_t reset_location = {.id = "weather_location_name",
                                          .type = CORE_CFG_TYPE_STRING,
                                          .reset_to_default = true};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &reset_location, 1, &result)
                == ESP_OK);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_string("weather_location_name", buf, &len)
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_core_generation_overflow(void)
{
    const char *max_generation =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":2,"
        "\"generation\":4294967295,\"values\":{\"language\":\"zh-CN\"}}";
    TEST_ASSERT(fixture_seed_and_configure(max_generation) == 0);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &value, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == UINT32_MAX && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", max_generation,
                               strlen(max_generation)));
    return 0;
}

static int test_schema_v2_location_mode(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    size_t schema_count = 0;
    const core_config_setting_t *schema = core_config_core_schema(&schema_count);
    TEST_ASSERT(schema != NULL && schema_count == 12);
    const core_config_setting_t *mode = NULL;
    for (size_t i = 0; i < schema_count; ++i) {
        if (strcmp(schema[i].id, "weather_location_mode") == 0) {
            mode = &schema[i];
            break;
        }
    }
    TEST_ASSERT(mode != NULL);
    TEST_ASSERT(mode->type == CORE_CFG_TYPE_ENUM);
    TEST_ASSERT(mode->has_default && mode->default_string != NULL
                && strcmp(mode->default_string, "auto_ip") == 0);
    TEST_ASSERT(mode->option_count == 2 && mode->options != NULL);
    TEST_ASSERT(strcmp(mode->options[0].value, "auto_ip") == 0);
    TEST_ASSERT(strcmp(mode->options[1].value, "manual") == 0);
    TEST_ASSERT(mode->label_zh != NULL && mode->label_en != NULL
                && mode->help_zh != NULL && mode->help_en != NULL);

    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("weather_location_mode", buf, &len) == ESP_OK
                && strcmp(buf, "auto_ip") == 0 && len == 8);

    core_config_value_t manual = {.id = "weather_location_mode",
                                  .type = CORE_CFG_TYPE_ENUM, .s = "manual"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &manual, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("weather_location_mode", buf, &len) == ESP_OK
                && strcmp(buf, "manual") == 0);
    char blob[TEST_BLOB_CAP];
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "\"format_version\":1") != NULL);
    TEST_ASSERT(strstr(blob, "\"schema_version\":3") != NULL);
    TEST_ASSERT(strstr(blob, "\"weather_location_mode\":\"manual\"") != NULL);

    core_config_value_t auto_ip = {.id = "weather_location_mode",
                                   .type = CORE_CFG_TYPE_ENUM, .s = "auto_ip"};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &auto_ip, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 1 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("weather_location_mode", buf, &len) == ESP_OK
                && strcmp(buf, "manual") == 0);

    const char *old_schema =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":4,\"values\":{\"weather_latitude\":31.2304,"
        "\"weather_longitude\":121.4737}}";
    TEST_ASSERT(fixture_seed_and_configure(old_schema) == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("weather_location_mode", buf, &len) == ESP_OK
                && strcmp(buf, "auto_ip") == 0);
    double n = 0.0;
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n) == ESP_OK
                && n == 31.2304);
    TEST_ASSERT(core_config_get_core_number("weather_longitude", &n) == ESP_OK
                && n == 121.4737);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK
                && generation == 4);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", old_schema,
                               strlen(old_schema)));
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &manual, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 5 && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "\"schema_version\":3") != NULL);
    TEST_ASSERT(strstr(blob, "\"weather_location_mode\":\"manual\"") != NULL);
    TEST_ASSERT(strstr(blob, "\"weather_latitude\":31.2304") != NULL);
    TEST_ASSERT(strstr(blob, "\"weather_longitude\":121.4737") != NULL);
    return 0;
}


static int test_core_schema_v3_shell_display_settings(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    char buf[16];
    size_t len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("display_brightness", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "percent_100") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("screen_off_timeout", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "off") == 0);

    core_config_value_t values[] = {
        {.id = "display_brightness", .type = CORE_CFG_TYPE_ENUM, .s = "percent_40"},
        {.id = "screen_off_timeout", .type = CORE_CFG_TYPE_ENUM, .s = "seconds_300"},
    };
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                       values, 2, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1
                && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("display_brightness", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "percent_40") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("screen_off_timeout", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "seconds_300") == 0);
    char blob[TEST_BLOB_CAP];
    TEST_ASSERT(read_core_blob(blob, sizeof blob));
    TEST_ASSERT(strstr(blob, "\"display_brightness\":\"percent_40\"") != NULL);
    TEST_ASSERT(strstr(blob, "\"screen_off_timeout\":\"seconds_300\"") != NULL);
    TEST_ASSERT(strstr(blob, "\"schema_version\":3") != NULL);

    core_config_value_t bad_brightness = {
        .id = "display_brightness", .type = CORE_CFG_TYPE_ENUM, .s = "percent_55"};
    core_config_value_t bad_timeout = {
        .id = "screen_off_timeout", .type = CORE_CFG_TYPE_ENUM, .s = "seconds_90"};
    core_config_patch_result_t bad_result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                       &bad_brightness, 1, &bad_result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(bad_result.generation == 1
                && bad_result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                       &bad_timeout, 1, &bad_result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(bad_result.generation == 1);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK
                && generation == 1);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("display_brightness", buf, &len) == ESP_OK
                && strcmp(buf, "percent_40") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("screen_off_timeout", buf, &len) == ESP_OK
                && strcmp(buf, "seconds_300") == 0);

    const char *v2 =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":2,"
        "\"generation\":4,\"values\":{\"language\":\"en-US\","
        "\"weather_enabled\":false}}";
    TEST_ASSERT(fixture_seed_and_configure(v2) == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK
                && strcmp(buf, "en-US") == 0);
    bool enabled = true;
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", &enabled) == ESP_OK
                && !enabled);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("display_brightness", buf, &len) == ESP_OK
                && strcmp(buf, "percent_100") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("screen_off_timeout", buf, &len) == ESP_OK
                && strcmp(buf, "off") == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                       values, 2, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 5
                && result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION);
    TEST_ASSERT(fixture_reload_keeping_nvs() == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("display_brightness", buf, &len) == ESP_OK
                && strcmp(buf, "percent_40") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("screen_off_timeout", buf, &len) == ESP_OK
                && strcmp(buf, "seconds_300") == 0);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_core_enum("language", buf, &len) == ESP_OK
                && strcmp(buf, "en-US") == 0);
    return 0;
}

static int test_app_register_defaults_and_read_validation(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    bool b = false;
    uint32_t generation = 1;
    uint32_t version = 0;
    TEST_ASSERT(core_config_get_app_bool("today", "weather_enabled", &b) == ESP_OK && b);
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 0);
    TEST_ASSERT(core_config_get_app_schema_version("today", &version) == ESP_OK
                && version == 2);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(core_config_get_app_bool("unknown", "weather_enabled", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "unknown", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "language", &b)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_app_bool("today", "weather_enabled", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_register_app("Bad Id", 2, app_settings, 5)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_register_app("other", 0, app_settings, 5)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_register_app("other", 2, NULL, 5)
                == ESP_ERR_NOMI_VALIDATION);
    core_config_setting_t no_default = fixture_bool_setting();
    no_default.has_default = false;
    TEST_ASSERT(core_config_register_app("other", 2, &no_default, 1)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_app_patch_writes_full_file_and_generation(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    listener_record_t record = {0};
    order_counter = 0;
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record) == ESP_OK);
    core_config_value_t patch[] = {
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
    };
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, patch, 2, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == 2);
    int32_t i = 0;
    TEST_ASSERT(core_config_get_app_int("today", "weather_refresh_minutes", &i)
                == ESP_OK && i == 60);
    TEST_ASSERT(record.count == 1 && record.app_id != NULL
                && strcmp(record.app_id, "today") == 0);
    cJSON *root = parse_config_file("/data/apps/today/config.json");
    TEST_ASSERT(root != NULL);
    TEST_ASSERT(strcmp(cJSON_GetObjectItemCaseSensitive(root, "format")->valuestring,
                       "nomi.app-config") == 0);
    TEST_ASSERT(strcmp(cJSON_GetObjectItemCaseSensitive(root, "app_id")->valuestring,
                       "today") == 0);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(root, "schema_version")->valuedouble
                == 2);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(root, "generation")->valuedouble == 1);
    cJSON *values = cJSON_GetObjectItemCaseSensitive(root, "values");
    TEST_ASSERT(values != NULL && cJSON_GetArraySize(values) == 5);
    TEST_ASSERT(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(values, "weather_enabled")));
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(values, "weather_refresh_minutes")
                    ->valuedouble == 60);
    cJSON_Delete(root);

    core_config_value_t second = {.id = "weather_location_name",
                                  .type = CORE_CFG_TYPE_STRING, .s = "北京"};
    TEST_ASSERT(core_config_app_patch("today", 2, true, 1, &second, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 2);
    char text[32];
    size_t text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_string("today", "weather_location_name", text,
                                           &text_len) == ESP_OK);
    TEST_ASSERT(text_len == 7 && strcmp(text, "北京") == 0);
    root = parse_config_file("/data/apps/today/config.json");
    TEST_ASSERT(root != NULL);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(root, "generation")->valuedouble == 2);
    cJSON_Delete(root);

    TEST_ASSERT(snapshot_config_file("/data/apps/today/config.json"));
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, NULL, 0, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 2 && record.count == 2);
    TEST_ASSERT(config_file_matches_snapshot("/data/apps/today/config.json"));
    return 0;
}

static int test_app_patch_validation_and_atomicity(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    listener_record_t record = {0};
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record) == ESP_OK);
    core_config_value_t initial = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                   .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &initial, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 1 && record.count == 1);
    TEST_ASSERT(snapshot_config_file("/data/apps/today/config.json"));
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
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &bad[i], 1, &result)
                    == ESP_ERR_NOMI_VALIDATION);
        TEST_ASSERT(result.generation == 1 && result.schema_version == 2);
        TEST_ASSERT(record.count == 1);
        TEST_ASSERT(config_file_matches_snapshot("/data/apps/today/config.json"));
    }
    core_config_value_t duplicate[2] = {
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = true},
    };
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, duplicate, 2, &result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, NULL, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &initial, 1, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_app_patch("today", 3, false, 0, &initial, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 1 && result.schema_version == 2);
    TEST_ASSERT(core_config_app_patch("today", 2, true, 0, &initial, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == 1 && record.count == 1);
    TEST_ASSERT(config_file_matches_snapshot("/data/apps/today/config.json"));
    core_config_value_t reset_language = {.id = "language",
                                          .type = CORE_CFG_TYPE_ENUM,
                                          .reset_to_default = true};
    TEST_ASSERT(core_config_app_patch("today", 2, true, 1, &reset_language, 1,
                                      &result) == ESP_OK);
    TEST_ASSERT(result.generation == 2 && record.count == 2);
    char text[16];
    size_t text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK);
    TEST_ASSERT(strcmp(text, "zh-CN") == 0);
    return 0;
}

static int test_app_patch_storage_failures(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    listener_record_t record = {0};
    TEST_ASSERT(core_config_add_listener(record_listener_a, &record) == ESP_OK);
    core_config_value_t en_us = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_value_t zh_cn = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "zh-CN"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 1 && record.count == 1);
    TEST_ASSERT(snapshot_config_file("/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_FULL, 0));
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &zh_cn, 1, &result)
                == ESP_ERR_NOMI_STORAGE_FULL);
    char text[16];
    size_t text_len = sizeof text;
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "en-US") == 0);
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 1);
    TEST_ASSERT(record.count == 1);
    TEST_ASSERT(config_file_matches_snapshot("/data/apps/today/config.json"));
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &zh_cn, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 2 && record.count == 2);
    TEST_ASSERT(snapshot_config_file("/data/apps/today/config.json"));
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES + 1);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_STORAGE_FULL);
    text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "zh-CN") == 0);
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 2);
    TEST_ASSERT(record.count == 2);
    TEST_ASSERT(config_file_matches_snapshot("/data/apps/today/config.json"));
    fake_storage_set_free_space(&fake, 3u * 1024u * 1024u);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 3);
    return 0;
}

static int test_app_load_migration_and_higher_versions(void)
{
    const char *path = "/data/apps/today/config.json";
    const char *old_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":4,\"values\":{\"language\":\"en-US\","
        "\"weather_refresh_minutes\":5,\"weather_location_name\":\"上海\","
        "\"unknown\":1}}";
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(fake_storage_seed(&fake, path, old_schema, strlen(old_schema)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    bool b = true;
    TEST_ASSERT(core_config_get_app_bool("today", "weather_enabled", &b) == ESP_OK
                && b == true);
    int32_t i = 0;
    TEST_ASSERT(core_config_get_app_int("today", "weather_refresh_minutes", &i)
                == ESP_OK && i == 30);
    double n = 0.0;
    TEST_ASSERT(core_config_get_app_number("today", "weather_latitude", &n)
                == ESP_OK && n == 22.5);
    char text[16];
    size_t text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "en-US") == 0);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 4);
    uint32_t version = 0;
    TEST_ASSERT(core_config_get_app_schema_version("today", &version) == ESP_OK
                && version == 2);
    TEST_ASSERT(fake_storage_equal(&fake, path, old_schema, strlen(old_schema)));
    core_config_value_t zh_cn = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "zh-CN"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, true, 4, &zh_cn, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 5 && result.schema_version == 2);
    cJSON *root = parse_config_file(path);
    TEST_ASSERT(root != NULL);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(root, "schema_version")->valuedouble
                == 2);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(root, "generation")->valuedouble == 5);
    cJSON *values = cJSON_GetObjectItemCaseSensitive(root, "values");
    TEST_ASSERT(values != NULL && cJSON_GetArraySize(values) == 5);
    TEST_ASSERT(cJSON_GetObjectItemCaseSensitive(values, "unknown") == NULL);
    cJSON_Delete(root);

    const char *higher_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":3,\"generation\":7,\"values\":{\"language\":\"en-US\","
        "\"weather_refresh_minutes\":60}}";
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, path, higher_schema, strlen(higher_schema)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "en-US") == 0);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &zh_cn, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(result.generation == 7 && result.schema_version == 2);
    TEST_ASSERT(fake_storage_equal(&fake, path, higher_schema, strlen(higher_schema)));

    const char *higher_format =
        "{\"format\":\"nomi.app-config\",\"format_version\":2,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":8,\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, path, higher_format, strlen(higher_format)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "en-US") == 0);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &zh_cn, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_storage_equal(&fake, path, higher_format, strlen(higher_format)));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, path, "{bad", 4));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, path));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt",
                                   "{bad", 4));
    generation = 1;
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 0);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &zh_cn, 1, &result)
                == ESP_OK);
    TEST_ASSERT(result.generation == 1);
    TEST_ASSERT(fake_storage_find(&fake, path) != NULL);

    const char *backup =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":3,\"values\":{\"weather_enabled\":true,"
        "\"weather_refresh_minutes\":30,\"weather_latitude\":22.5,"
        "\"weather_location_name\":\"上海\",\"language\":\"en-US\"}}";
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak",
                                  backup, strlen(backup)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_enum("today", "language", text, &text_len)
                == ESP_OK && strcmp(text, "en-US") == 0);
    generation = 0;
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 3);
    TEST_ASSERT(fake_storage_equal(&fake, path, backup, strlen(backup)));
    return 0;
}

static int test_app_values_quota_and_empty_schema(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    core_config_setting_t many_settings[32];
    char ids[32][8];
    static char long_value[1001];
    memset(long_value, 'a', 1000);
    long_value[1000] = '\0';
    for (size_t i = 0; i < 32; ++i) {
        int written = snprintf(ids[i], sizeof ids[i], "s%02zu", i);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof ids[i]);
        many_settings[i] = fixture_string_setting();
        many_settings[i].id = ids[i];
        many_settings[i].max_length = 1000;
        many_settings[i].default_string = "x";
    }
    TEST_ASSERT(core_config_register_app("many", 1, many_settings, 32) == ESP_OK);
    core_config_value_t patch[32];
    for (size_t i = 0; i < 32; ++i) {
        patch[i].id = ids[i];
        patch[i].type = CORE_CFG_TYPE_STRING;
        patch[i].s = long_value;
    }
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("many", 1, false, 0, patch, 32, &result)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(result.generation == 0);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/many/config.json"));
    char text[8];
    size_t text_len = sizeof text;
    TEST_ASSERT(core_config_get_app_string("many", "s00", text, &text_len) == ESP_OK
                && strcmp(text, "x") == 0);

    TEST_ASSERT(core_config_register_app("empty", 1, NULL, 0) == ESP_OK);
    uint32_t version = 0;
    TEST_ASSERT(core_config_get_app_schema_version("empty", &version) == ESP_OK
                && version == 1);
    TEST_ASSERT(core_config_app_patch("empty", 1, false, 0, NULL, 0, &result)
                == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/empty/config.json"));
    core_config_value_t unknown = {.id = "unknown", .type = CORE_CFG_TYPE_BOOL,
                                   .b = true};
    TEST_ASSERT(core_config_app_patch("empty", 1, false, 0, &unknown, 1, &result)
                == ESP_ERR_NOMI_VALIDATION);
    bool b = false;
    TEST_ASSERT(core_config_get_app_bool("empty", "unknown", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_app_getter_buffers_and_generation_overflow(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    bool b = false;
    TEST_ASSERT(core_config_get_app_bool("Bad Id", "weather_enabled", &b)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_app_bool(NULL, "weather_enabled", &b)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_app_bool("custom", "weather_enabled", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "unknown", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "language", &b)
                == ESP_ERR_NOMI_VALIDATION);
    char buf[64];
    memset(buf, 0xEE, sizeof buf);
    size_t len = 4;
    TEST_ASSERT(core_config_get_app_string("today", "weather_location_name", buf,
                                           &len) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 7);
    for (size_t j = 0; j < sizeof buf; ++j) {
        TEST_ASSERT((unsigned char)buf[j] == 0xEE);
    }
    len = sizeof buf;
    TEST_ASSERT(core_config_get_app_string("today", "weather_location_name", buf,
                                           &len) == ESP_OK);
    TEST_ASSERT(len == 7 && strcmp(buf, "上海") == 0);
    len = 2;
    TEST_ASSERT(core_config_get_app_enum("today", "language", buf, &len)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 6);
    len = sizeof buf;
    TEST_ASSERT(core_config_get_app_enum("today", "language", buf, &len) == ESP_OK);
    TEST_ASSERT(len == 6 && strcmp(buf, "zh-CN") == 0);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_get_app_generation("Bad Id", &generation)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_app_generation("custom", &generation)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_generation("today", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    uint32_t version = 0;
    TEST_ASSERT(core_config_get_app_schema_version("custom", &version)
                == ESP_ERR_NOMI_NOT_FOUND);

    const char *max_generation =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":4294967295,\"values\":{"
        "\"weather_enabled\":true,\"weather_refresh_minutes\":30,"
        "\"weather_latitude\":22.5,\"weather_location_name\":\"上海\","
        "\"language\":\"zh-CN\"}}";
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json",
                                  max_generation, strlen(max_generation)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    core_config_value_t en_us = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(result.generation == UINT32_MAX && result.schema_version == 2);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json",
                                   max_generation, strlen(max_generation)));
    return 0;
}

static int test_future_version_minimal_headers_are_read_only(void)
{
    const char *core_future =
        "{\"format\":\"nomi.core-config\",\"format_version\":2}";
    TEST_ASSERT(fixture_seed_and_configure(core_future) == 0);
    core_config_value_t en_us = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", core_future,
                               strlen(core_future)));
    const char *core_future_schema =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,"
        "\"schema_version\":4}";
    TEST_ASSERT(fixture_seed_and_configure(core_future_schema) == 0);
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_nvs_equal(&nvs, "nomi_cfg", "core", core_future_schema,
                               strlen(core_future_schema)));

    TEST_ASSERT(fixture_reset() == 0);
    make_app_settings();
    const char *path = "/data/apps/today/config.json";
    const char *app_future =
        "{\"format\":\"nomi.app-config\",\"format_version\":2}";
    TEST_ASSERT(fake_storage_seed(&fake, path, app_future, strlen(app_future)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_storage_equal(&fake, path, app_future, strlen(app_future)));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    const char *app_future_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":3}";
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, path, app_future_schema,
                                  strlen(app_future_schema)));
    TEST_ASSERT(core_config_register_app("today", 2, app_settings, 5) == ESP_OK);
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, &en_us, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(fake_storage_equal(&fake, path, app_future_schema,
                                   strlen(app_future_schema)));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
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
        {"test_schema_v2_location_mode", test_schema_v2_location_mode},
        {"test_core_schema_v3_shell_display_settings",
         test_core_schema_v3_shell_display_settings},
        {"test_app_register_defaults_and_read_validation",
         test_app_register_defaults_and_read_validation},
        {"test_app_patch_writes_full_file_and_generation",
         test_app_patch_writes_full_file_and_generation},
        {"test_app_patch_validation_and_atomicity",
         test_app_patch_validation_and_atomicity},
        {"test_app_patch_storage_failures", test_app_patch_storage_failures},
        {"test_app_load_migration_and_higher_versions",
         test_app_load_migration_and_higher_versions},
        {"test_app_values_quota_and_empty_schema",
         test_app_values_quota_and_empty_schema},
        {"test_app_getter_buffers_and_generation_overflow",
         test_app_getter_buffers_and_generation_overflow},
        {"test_future_version_minimal_headers_are_read_only",
         test_future_version_minimal_headers_are_read_only},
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
