#include <math.h>
#include <stdio.h>

#include "config_fixtures.h"
#include "nomi/config.h"
#include "nomi/config_internal.h"
#include "test_support.h"

static int test_accepts_valid_values(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = true};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 10};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.i = 180;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = -90.0};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.n = 90.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "上海"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "zh-CN"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.s = "en-US";
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    return 0;
}

static int test_reset_rules(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {
        .id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT,
        .reset_to_default = true, .i = 9999,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){
        .id = "weather_location_name", .type = CORE_CFG_TYPE_STRING,
        .reset_to_default = true, .s = NULL,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){
        .id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_STRING,
        .reset_to_default = true,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_wrong_types_and_ranges(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 9};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.i = 181;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value = (core_config_value_t){.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_STRING};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    value = (core_config_value_t){.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = NAN};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = INFINITY;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = -91.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = 91.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    value = (core_config_value_t){.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "fr"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = NULL;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    core_config_setting_t short_string = fixture_string_setting();
    short_string.max_length = 3;
    core_config_setting_t short_settings[] = {short_string};
    value = (core_config_value_t){.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "中"};
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_OK);
    value.s = "中文";
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = "abcd";
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = NULL;
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_bad_ids_and_pointers(void)
{
    core_config_setting_t settings[] = {fixture_bool_setting()};
    core_config_value_t value = {.id = "unknown", .type = CORE_CFG_TYPE_BOOL, .b = true};
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.id = NULL;
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.id = "weather_enabled";
    TEST_ASSERT(core_config_validate_value(NULL, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_value(settings, 1, NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_value(NULL, 0, &value) == ESP_ERR_NOMI_VALIDATION);
    value = (core_config_value_t){
        .id = "weather_enabled", .type = CORE_CFG_TYPE_INT, .reset_to_default = true,
    };
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    int failed = 0;
    failed |= test_accepts_valid_values();
    failed |= test_reset_rules();
    failed |= test_rejects_wrong_types_and_ranges();
    failed |= test_rejects_bad_ids_and_pointers();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_config_value\n");
    return 0;
}
