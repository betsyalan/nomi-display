#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config_fixtures.h"
#include "nomi/config.h"
#include "nomi/config_internal.h"
#include "test_support.h"

static const size_t kMaxCount = 32;

static int test_accepts_valid_and_optional_schema(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    TEST_ASSERT(core_config_validate_settings(settings, 5, kMaxCount, true) == ESP_OK);
    TEST_ASSERT(core_config_validate_settings(NULL, 0, kMaxCount, true) == ESP_OK);

    core_config_setting_t optional = fixture_bool_setting();
    optional.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&optional, 1, kMaxCount, false) == ESP_OK);
    TEST_ASSERT(core_config_validate_settings(&optional, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_count_boundaries(void)
{
    core_config_setting_t one = fixture_bool_setting();
    TEST_ASSERT(core_config_validate_settings(NULL, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 2, 1, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 1, 0, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 1, kMaxCount, false) == ESP_OK);

    core_config_setting_t too_many[33];
    for (size_t i = 0; i < 33; ++i) {
        too_many[i] = fixture_bool_setting();
    }
    TEST_ASSERT(core_config_validate_settings(too_many, 33, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    core_config_setting_t thirty_two[32];
    char ids[32][8];
    for (size_t i = 0; i < 32; ++i) {
        int written = snprintf(ids[i], sizeof(ids[i]), "s%02zu", i);
        TEST_ASSERT(written > 0 && written < (int)sizeof(ids[i]));
        thirty_two[i] = fixture_bool_setting();
        thirty_two[i].id = ids[i];
    }
    TEST_ASSERT(core_config_validate_settings(thirty_two, 32, kMaxCount, true) == ESP_OK);
    return 0;
}

static int test_rejects_bad_ids_and_duplicates(void)
{
    core_config_setting_t s = fixture_bool_setting();
    char max_id[33];
    memset(max_id, 'a', 32);
    max_id[32] = '\0';
    s.id = max_id;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);

    char too_long_id[34];
    memset(too_long_id, 'a', 33);
    too_long_id[33] = '\0';
    const char *bad_ids[] = {"", "Show", "1show", "show-seconds", "show.seconds", too_long_id};
    for (size_t i = 0; i < sizeof(bad_ids) / sizeof(bad_ids[0]); ++i) {
        s = fixture_bool_setting();
        s.id = bad_ids[i];
        TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    }

    core_config_setting_t duplicate[2] = {fixture_bool_setting(), fixture_bool_setting()};
    TEST_ASSERT(core_config_validate_settings(duplicate, 2, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_bad_types_and_text(void)
{
    core_config_setting_t s = fixture_bool_setting();
    s.type = (core_cfg_type_t)99;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    char max_label[65];
    char too_long_label[66];
    char max_help[161];
    char too_long_help[162];
    char max_unit[17];
    char too_long_unit[18];
    memset(max_label, 'a', 64);
    max_label[64] = '\0';
    memset(too_long_label, 'a', 65);
    too_long_label[65] = '\0';
    memset(max_help, 'a', 160);
    max_help[160] = '\0';
    memset(too_long_help, 'a', 161);
    too_long_help[161] = '\0';
    memset(max_unit, 'a', 16);
    max_unit[16] = '\0';
    memset(too_long_unit, 'a', 17);
    too_long_unit[17] = '\0';

    s = fixture_bool_setting();
    s.label_zh = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.label_zh = "";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.label_zh = max_label;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.label_zh = too_long_label;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_bool_setting();
    s.label_en = "";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    s = fixture_bool_setting();
    s.help_zh = max_help;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.help_zh = too_long_help;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.help_zh = NULL;
    s.unit = max_unit;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.unit = too_long_unit;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_int_and_number_rules(void)
{
    core_config_setting_t s = fixture_int_setting();
    s.min_int = 181;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_int_setting();
    s.default_int = 9;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_int = 181;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_int = 10;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.default_int = 180;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.has_default = false;
    s.default_int = 999;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);

    s = fixture_number_setting();
    s.min_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.max_number = INFINITY;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = 1.0;
    s.max_number = 0.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = NAN;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.max_number = INFINITY;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = 1.0;
    s.max_number = 0.0;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = INFINITY;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = -91.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = 90.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.has_default = false;
    s.default_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    return 0;
}

static int test_string_rules(void)
{
    core_config_setting_t s = fixture_string_setting();
    s.max_length = 0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.max_length = 1025;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.max_length = 1;
    s.default_string = "a";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.max_length = 1024;
    s.default_string = "上海";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.max_length = 3;
    s.default_string = "中";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.default_string = "中文";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_string = "abcd";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_string = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.has_default = false;
    s.default_string = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    return 0;
}

static int test_enum_rules(void)
{
    core_config_setting_t e = fixture_enum_setting();
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);

    e.options = NULL;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    e = fixture_enum_setting();
    e.option_count = 0;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    e = fixture_enum_setting();
    e.default_string = "fr";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);

    core_cfg_option_t options[2] = {
        fixture_language_options[0], fixture_language_options[1],
    };
    e = fixture_enum_setting();
    e.options = options;
    e.default_string = "zh-CN";
    options[1].value = "Bad";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[1].value = "zh-CN";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[1].value = "en-US";
    options[1].value = "Asia/Shanghai";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[1].value = "en-US";
    options[0].label_zh = NULL;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_zh = "中文";
    options[0].label_en = "";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_en = "Chinese";
    char max_option_label[65];
    char too_long_option_label[66];
    memset(max_option_label, 'a', 64);
    max_option_label[64] = '\0';
    memset(too_long_option_label, 'a', 65);
    too_long_option_label[65] = '\0';
    options[0].label_zh = max_option_label;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[0].label_zh = too_long_option_label;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_zh = "中文";

    const char *invalid_option_values[] = {"", "-bad", "bad value", "bad!", "中文"};
    for (size_t i = 0; i < sizeof(invalid_option_values) / sizeof(invalid_option_values[0]); ++i) {
        options[1].value = invalid_option_values[i];
        TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    }
    char max_option_value[33];
    char too_long_option_value[34];
    memset(max_option_value, 'a', 32);
    max_option_value[32] = '\0';
    memset(too_long_option_value, 'a', 33);
    too_long_option_value[33] = '\0';
    options[1].value = max_option_value;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[1].value = too_long_option_value;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[1].value = "en-US";

    core_cfg_option_t many[9];
    char values[9][4];
    for (size_t i = 0; i < 9; ++i) {
        int written = snprintf(values[i], sizeof(values[i]), "v%zu", i);
        TEST_ASSERT(written > 0 && written < (int)sizeof(values[i]));
        many[i].value = values[i];
        many[i].label_zh = "选项";
        many[i].label_en = "Option";
    }
    e = fixture_enum_setting();
    e.options = many;
    e.option_count = 9;
    e.default_string = values[0];
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    e.option_count = 8;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    return 0;
}

int main(void)
{
    int failed = 0;
    failed |= test_accepts_valid_and_optional_schema();
    failed |= test_count_boundaries();
    failed |= test_rejects_bad_ids_and_duplicates();
    failed |= test_rejects_bad_types_and_text();
    failed |= test_int_and_number_rules();
    failed |= test_string_rules();
    failed |= test_enum_rules();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_config_schema\n");
    return 0;
}
