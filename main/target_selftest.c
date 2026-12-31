#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nomi/config_internal.h"
#include "nomi/storage.h"
#include "nomi/storage_internal.h"
#include "nomi/storage_target.h"
#include "nvs.h"

#define SELFTEST_PHASE_NAMESPACE "nomi_test"
#define SELFTEST_PHASE_KEY "selftest_phase"
#define SELFTEST_APP_ID "today"
#define SELFTEST_SETTINGS_VERSION 2u

static const char *TAG = "nomi.selftest";

static const core_cfg_option_t language_options[] = {
    {.value = "zh-CN", .label_zh = "中文", .label_en = "Chinese"},
    {.value = "en-US", .label_zh = "English", .label_en = "English"},
};

static const core_config_setting_t test_settings[] = {
    {
        .id = "weather_enabled",
        .type = CORE_CFG_TYPE_BOOL,
        .has_default = true,
        .default_bool = true,
        .label_zh = "启用天气",
        .label_en = "Enable weather",
    },
    {
        .id = "weather_refresh_minutes",
        .type = CORE_CFG_TYPE_INT,
        .has_default = true,
        .default_int = 30,
        .min_int = 10,
        .max_int = 180,
        .label_zh = "刷新间隔",
        .label_en = "Refresh interval",
    },
    {
        .id = "weather_latitude",
        .type = CORE_CFG_TYPE_NUMBER,
        .has_default = true,
        .default_number = 22.5,
        .min_number = -90.0,
        .max_number = 90.0,
        .label_zh = "纬度",
        .label_en = "Latitude",
    },
    {
        .id = "weather_location_name",
        .type = CORE_CFG_TYPE_STRING,
        .has_default = true,
        .default_string = "上海",
        .max_length = 64,
        .label_zh = "位置",
        .label_en = "Location",
    },
    {
        .id = "language",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "zh-CN",
        .options = language_options,
        .option_count = 2,
        .label_zh = "语言",
        .label_en = "Language",
    },
};

static const char recover_json[] =
    "{\"format\":\"nomi.app-config\",\"format_version\":1,"
    "\"app_id\":\"recover\",\"schema_version\":2,\"generation\":7,"
    "\"values\":{\"weather_enabled\":true,\"weather_refresh_minutes\":30,"
    "\"weather_latitude\":22.5,\"weather_location_name\":\"上海\","
    "\"language\":\"en-US\"}}";
static const char future_json[] =
    "{\"format\":\"nomi.app-config\",\"format_version\":2}";

static int s_failures;
static char s_config_before[CORE_STORAGE_APP_CONFIG_FILE_MAX];
static char s_config_after[CORE_STORAGE_APP_CONFIG_FILE_MAX];

#define TARGET_CHECK(condition)                                              \
    do {                                                                     \
        if (!(condition)) {                                                  \
            ESP_LOGE(TAG, "assert failed: %s", #condition);                  \
            return false;                                                    \
        }                                                                    \
    } while (0)

static bool path_is_directory(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

static bool raw_write_file(const char *path, const void *data, size_t len)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    size_t written = fwrite(data, 1, len, file);
    bool ok = written == len && fflush(file) == 0;
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

static bool raw_file_equals(const char *path, const void *data, size_t len)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    char buffer[512];
    if (len > sizeof buffer) {
        fclose(file);
        return false;
    }
    size_t got = fread(buffer, 1, len, file);
    bool ok = got == len && fgetc(file) == EOF && memcmp(buffer, data, len) == 0;
    fclose(file);
    return ok;
}

static size_t raw_read_file(const char *path, void *out, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return SIZE_MAX;
    }
    size_t got = fread(out, 1, capacity, file);
    bool failed = ferror(file) != 0 || fgetc(file) != EOF;
    if (fclose(file) != 0) {
        failed = true;
    }
    return failed ? SIZE_MAX : got;
}

static bool ensure_test_app_dir(const char *app_id)
{
    char path[128];
    int written = snprintf(path, sizeof path, "/data/apps/%s", app_id);
    if (written < 0 || (size_t)written >= sizeof path) {
        return false;
    }
    if (mkdir(path, 0777) != 0 && errno != EEXIST) {
        return false;
    }
    return path_is_directory(path);
}

static bool read_phase(uint8_t *out_phase)
{
    nvs_handle_t handle;
    esp_err_t error = nvs_open(SELFTEST_PHASE_NAMESPACE, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        return false;
    }
    error = nvs_get_u8(handle, SELFTEST_PHASE_KEY, out_phase);
    nvs_close(handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        *out_phase = 0;
        return true;
    }
    return error == ESP_OK;
}

static bool write_phase(uint8_t phase)
{
    nvs_handle_t handle;
    esp_err_t error = nvs_open(SELFTEST_PHASE_NAMESPACE, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        return false;
    }
    error = nvs_set_u8(handle, SELFTEST_PHASE_KEY, phase);
    if (error == ESP_OK) {
        error = nvs_commit(handle);
    }
    nvs_close(handle);
    return error == ESP_OK;
}

static bool test_directories(void)
{
    TARGET_CHECK(path_is_directory("/data"));
    TARGET_CHECK(path_is_directory("/data/apps"));
    TARGET_CHECK(path_is_directory("/data/weather"));
    TARGET_CHECK(path_is_directory("/data/system"));
    return true;
}

static bool test_core_config_persistence(void)
{
    uint32_t generation = 99;
    TARGET_CHECK(core_config_get_core_generation(&generation) == ESP_OK);
    TARGET_CHECK(generation == 0);
    bool enabled = false;
    TARGET_CHECK(core_config_get_core_bool("weather_enabled", &enabled) == ESP_OK);
    TARGET_CHECK(enabled);
    core_config_value_t patch[] = {
        {.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "en-US"},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
    };
    core_config_patch_result_t result = {0};
    TARGET_CHECK(core_config_core_patch(1, false, 0, patch, 2, &result) == ESP_OK);
    TARGET_CHECK(result.generation == 1);
    char text[32];
    size_t len = sizeof text;
    TARGET_CHECK(core_config_get_core_enum("language", text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    int32_t minutes = 0;
    TARGET_CHECK(core_config_get_core_int("weather_refresh_minutes", &minutes) == ESP_OK);
    TARGET_CHECK(minutes == 60);
    core_config_config_t config = {.nvs = core_storage_target_nvs_backend()};
    TARGET_CHECK(core_config_configure(&config) == ESP_OK);
    TARGET_CHECK(core_config_get_core_generation(&generation) == ESP_OK);
    TARGET_CHECK(generation == 1);
    len = sizeof text;
    TARGET_CHECK(core_config_get_core_enum("language", text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    return true;
}

static bool test_app_config_persistence(void)
{
    struct stat info;
    TARGET_CHECK(stat("/data/apps/today/config.json", &info) != 0 && errno == ENOENT);
    TARGET_CHECK(core_config_register_app(SELFTEST_APP_ID, SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    char text[32];
    size_t len = sizeof text;
    TARGET_CHECK(core_config_get_app_enum(SELFTEST_APP_ID, "language", text, &len)
                 == ESP_OK);
    TARGET_CHECK(strcmp(text, "zh-CN") == 0);
    TARGET_CHECK(stat("/data/apps/today/config.json", &info) != 0 && errno == ENOENT);
    core_config_value_t patch[] = {
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = 31.2},
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "上海"},
        {.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "en-US"},
    };
    core_config_patch_result_t result = {0};
    TARGET_CHECK(core_config_app_patch(SELFTEST_APP_ID, SELFTEST_SETTINGS_VERSION, false, 0,
                                       patch, 5, &result) == ESP_OK);
    TARGET_CHECK(result.generation == 1);
    TARGET_CHECK(stat("/data/apps/today/config.json", &info) == 0 && info.st_size > 0);
    vTaskDelay(pdMS_TO_TICKS(2100));
    struct stat before;
    TARGET_CHECK(stat("/data/apps/today/config.json", &before) == 0);
    size_t before_len = raw_read_file("/data/apps/today/config.json", s_config_before,
                                      sizeof s_config_before);
    TARGET_CHECK(before_len != SIZE_MAX);
    core_config_patch_result_t empty_result = {0};
    TARGET_CHECK(core_config_app_patch(SELFTEST_APP_ID, SELFTEST_SETTINGS_VERSION, true, 1,
                                       NULL, 0, &empty_result) == ESP_OK);
    TARGET_CHECK(empty_result.generation == 1);
    struct stat after;
    TARGET_CHECK(stat("/data/apps/today/config.json", &after) == 0);
    TARGET_CHECK(after.st_size == before.st_size);
    TARGET_CHECK(after.st_mtime == before.st_mtime);
    size_t after_len = raw_read_file("/data/apps/today/config.json", s_config_after,
                                     sizeof s_config_after);
    TARGET_CHECK(after_len == before_len);
    TARGET_CHECK(memcmp(s_config_before, s_config_after, before_len) == 0);
    core_config_config_t config = {.nvs = core_storage_target_nvs_backend()};
    TARGET_CHECK(core_config_configure(&config) == ESP_OK);
    TARGET_CHECK(core_config_register_app(SELFTEST_APP_ID, SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    uint32_t generation = 0;
    TARGET_CHECK(core_config_get_app_generation(SELFTEST_APP_ID, &generation) == ESP_OK);
    TARGET_CHECK(generation == 1);
    len = sizeof text;
    TARGET_CHECK(core_config_get_app_enum(SELFTEST_APP_ID, "language", text, &len)
                 == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    int32_t minutes = 0;
    TARGET_CHECK(core_config_get_app_int(SELFTEST_APP_ID, "weather_refresh_minutes",
                                         &minutes) == ESP_OK);
    TARGET_CHECK(minutes == 60);
    double latitude = 0.0;
    TARGET_CHECK(core_config_get_app_number(SELFTEST_APP_ID, "weather_latitude", &latitude)
                 == ESP_OK);
    TARGET_CHECK(latitude == 31.2);
    bool weather_enabled = true;
    TARGET_CHECK(core_config_get_app_bool(SELFTEST_APP_ID, "weather_enabled",
                                          &weather_enabled) == ESP_OK);
    TARGET_CHECK(!weather_enabled);
    len = sizeof text;
    TARGET_CHECK(core_config_get_app_string(SELFTEST_APP_ID, "weather_location_name",
                                            text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "上海") == 0);
    return true;
}

static bool test_public_file_storage(void)
{
    static const uint8_t state_data[] = "target-state";
    static const uint8_t cache_data[] = "target-cache";
    uint8_t buffer[32];
    size_t len = sizeof buffer;
    TARGET_CHECK(core_storage_write_file_atomic(SELFTEST_APP_ID, CORE_STORAGE_AREA_STATE,
                                                "selftest.bin", state_data,
                                                sizeof state_data - 1) == ESP_OK);
    TARGET_CHECK(core_storage_read_file(SELFTEST_APP_ID, CORE_STORAGE_AREA_STATE,
                                        "selftest.bin", buffer, &len) == ESP_OK);
    TARGET_CHECK(len == sizeof state_data - 1);
    TARGET_CHECK(memcmp(buffer, state_data, len) == 0);
    len = sizeof buffer;
    TARGET_CHECK(core_storage_write_file_atomic(SELFTEST_APP_ID, CORE_STORAGE_AREA_CACHE,
                                                "selftest.bin", cache_data,
                                                sizeof cache_data - 1) == ESP_OK);
    TARGET_CHECK(core_storage_read_file(SELFTEST_APP_ID, CORE_STORAGE_AREA_CACHE,
                                        "selftest.bin", buffer, &len) == ESP_OK);
    TARGET_CHECK(len == sizeof cache_data - 1);
    TARGET_CHECK(memcmp(buffer, cache_data, len) == 0);
    TARGET_CHECK(core_storage_delete_file(SELFTEST_APP_ID, CORE_STORAGE_AREA_STATE,
                                          "selftest.bin") == ESP_OK);
    len = sizeof buffer;
    TARGET_CHECK(core_storage_read_file(SELFTEST_APP_ID, CORE_STORAGE_AREA_STATE,
                                        "selftest.bin", buffer, &len)
                 == ESP_ERR_NOMI_NOT_FOUND);
    TARGET_CHECK(core_storage_delete_file(SELFTEST_APP_ID, CORE_STORAGE_AREA_CACHE,
                                          "selftest.bin") == ESP_OK);
    return true;
}

static bool test_managed_recovery(void)
{
    TARGET_CHECK(ensure_test_app_dir("recover"));
    (void)remove("/data/apps/recover/config.json");
    (void)remove("/data/apps/recover/config.json.bak");
    (void)remove("/data/apps/recover/config.json.corrupt");
    TARGET_CHECK(raw_write_file("/data/apps/recover/config.json.bak", recover_json,
                                strlen(recover_json)));
    TARGET_CHECK(raw_write_file("/data/apps/recover/config.json", "{bad", 4));
    TARGET_CHECK(core_config_register_app("recover", SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    char text[32];
    size_t len = sizeof text;
    TARGET_CHECK(core_config_get_app_enum("recover", "language", text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    uint32_t generation = 0;
    TARGET_CHECK(core_config_get_app_generation("recover", &generation) == ESP_OK);
    TARGET_CHECK(generation == 7);
    struct stat info;
    TARGET_CHECK(stat("/data/apps/recover/config.json", &info) == 0 && info.st_size > 0);
    TARGET_CHECK(stat("/data/apps/recover/config.json.corrupt", &info) == 0);
    return true;
}

static bool test_future_version_read_only(void)
{
    TARGET_CHECK(ensure_test_app_dir("future"));
    (void)remove("/data/apps/future/config.json");
    (void)remove("/data/apps/future/config.json.corrupt");
    TARGET_CHECK(raw_write_file("/data/apps/future/config.json", future_json,
                                strlen(future_json)));
    TARGET_CHECK(core_config_register_app("future", SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TARGET_CHECK(core_config_app_patch("future", SELFTEST_SETTINGS_VERSION, false, 0,
                                       &value, 1, &result)
                 == ESP_ERR_NOMI_SCHEMA_VERSION);
    TARGET_CHECK(raw_file_equals("/data/apps/future/config.json", future_json,
                                 strlen(future_json)));
    return true;
}

static bool test_reboot_persistence(void)
{
    uint32_t generation = 0;
    TARGET_CHECK(core_config_get_core_generation(&generation) == ESP_OK);
    TARGET_CHECK(generation == 1);
    char text[32];
    size_t len = sizeof text;
    TARGET_CHECK(core_config_get_core_enum("language", text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    int32_t minutes = 0;
    TARGET_CHECK(core_config_get_core_int("weather_refresh_minutes", &minutes) == ESP_OK);
    TARGET_CHECK(minutes == 60);
    TARGET_CHECK(core_config_register_app(SELFTEST_APP_ID, SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    struct stat info;
    TARGET_CHECK(stat("/data/apps/today/config.json", &info) == 0 && info.st_size > 0);
    TARGET_CHECK(core_config_get_app_generation(SELFTEST_APP_ID, &generation) == ESP_OK);
    TARGET_CHECK(generation == 1);
    int32_t app_minutes = 0;
    TARGET_CHECK(core_config_get_app_int(SELFTEST_APP_ID, "weather_refresh_minutes",
                                         &app_minutes) == ESP_OK);
    TARGET_CHECK(app_minutes == 60);
    len = sizeof text;
    TARGET_CHECK(core_config_get_app_enum(SELFTEST_APP_ID, "language", text, &len)
                 == ESP_OK);
    TARGET_CHECK(strcmp(text, "en-US") == 0);
    double latitude = 0.0;
    TARGET_CHECK(core_config_get_app_number(SELFTEST_APP_ID, "weather_latitude", &latitude)
                 == ESP_OK);
    TARGET_CHECK(latitude == 31.2);
    bool weather_enabled = true;
    TARGET_CHECK(core_config_get_app_bool(SELFTEST_APP_ID, "weather_enabled",
                                          &weather_enabled) == ESP_OK);
    TARGET_CHECK(!weather_enabled);
    len = sizeof text;
    TARGET_CHECK(core_config_get_app_string(SELFTEST_APP_ID, "weather_location_name",
                                            text, &len) == ESP_OK);
    TARGET_CHECK(strcmp(text, "上海") == 0);
    TARGET_CHECK(core_config_register_app("recover", SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    TARGET_CHECK(core_config_get_app_generation("recover", &generation) == ESP_OK);
    TARGET_CHECK(generation == 7);
    TARGET_CHECK(core_config_register_app("future", SELFTEST_SETTINGS_VERSION,
                                          test_settings, 5) == ESP_OK);
    core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                                 .s = "en-US"};
    core_config_patch_result_t result = {0};
    TARGET_CHECK(core_config_app_patch("future", SELFTEST_SETTINGS_VERSION, false, 0,
                                       &value, 1, &result)
                 == ESP_ERR_NOMI_SCHEMA_VERSION);
    TARGET_CHECK(raw_file_equals("/data/apps/future/config.json", future_json,
                                 strlen(future_json)));
    return true;
}

static void run_test(uint8_t phase, const char *name, bool (*test)(void))
{
    bool ok = test();
    if (!ok) {
        s_failures += 1;
    }
    ESP_LOGI(TAG, "NOMI-TARGET-TEST phase=%u %s: %s", (unsigned)phase, name,
             ok ? "PASS" : "FAIL");
}

void nomi_target_selftest_run(void)
{
    uint8_t phase = 0;
    if (!read_phase(&phase) || phase > 1) {
        ESP_LOGE(TAG, "NOMI-TARGET-TEST invalid phase marker");
        return;
    }
    if (phase == 0) {
        run_test(phase, "directories", test_directories);
        run_test(phase, "core-config-persistence", test_core_config_persistence);
        run_test(phase, "app-config-persistence", test_app_config_persistence);
        run_test(phase, "public-file-storage", test_public_file_storage);
        run_test(phase, "managed-recovery", test_managed_recovery);
        run_test(phase, "future-version-read-only", test_future_version_read_only);
        if (s_failures == 0) {
            if (!write_phase(1)) {
                ESP_LOGE(TAG, "NOMI-TARGET-TEST RESULT: FAIL (cannot persist phase)");
                return;
            }
            ESP_LOGI(TAG, "NOMI-TARGET-TEST RESULT: PASS");
            ESP_LOGI(TAG, "NOMI-TARGET-TEST REBOOTING");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_restart();
        } else {
            ESP_LOGE(TAG, "NOMI-TARGET-TEST RESULT: FAIL");
        }
        return;
    }

    run_test(phase, "reboot-persistence", test_reboot_persistence);
    if (s_failures == 0) {
        ESP_LOGI(TAG, "NOMI-TARGET-TEST RESULT: PASS");
    } else {
        ESP_LOGE(TAG, "NOMI-TARGET-TEST RESULT: FAIL");
    }
}
