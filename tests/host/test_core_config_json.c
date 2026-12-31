#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "config_fixtures.h"
#include "nomi/config_json.h"
#include "test_support.h"

static void make_settings(core_config_setting_t settings[5])
{
    settings[0] = fixture_bool_setting();
    settings[1] = fixture_int_setting();
    settings[2] = fixture_number_setting();
    settings[3] = fixture_string_setting();
    settings[4] = fixture_enum_setting();
}

static int test_encode_app_exact_and_decode_round_trip(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, 5, &doc);
    doc.schema_version = 2;
    doc.generation = 3;
    char out[256];
    size_t out_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", settings, 5, out,
                                            sizeof out, &out_len) == ESP_OK);
    TEST_ASSERT(out_len == strlen(out));
    TEST_ASSERT(strcmp(out,
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":3,\"values\":{\"weather_enabled\":true,"
        "\"weather_refresh_minutes\":30,\"weather_latitude\":22.5,"
        "\"weather_location_name\":\"上海\",\"language\":\"zh-CN\"}}") == 0);
    core_config_doc_t decoded;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)out, strlen(out), "today",
                                            settings, 5, 2, &decoded) == ESP_OK);
    TEST_ASSERT(!decoded.read_only && decoded.generation == 3
                && decoded.schema_version == 2);
    TEST_ASSERT(decoded.present[0] && decoded.present[4]);
    TEST_ASSERT(decoded.values[0].b == true && decoded.values[1].i == 30);
    TEST_ASSERT(decoded.values[2].n == 22.5);
    TEST_ASSERT(strcmp(decoded.values[3].s, "上海") == 0);
    TEST_ASSERT(strcmp(decoded.values[4].s, "zh-CN") == 0);
    core_config_doc_t copy;
    TEST_ASSERT(core_config_doc_copy(&copy, &decoded) == ESP_OK);
    TEST_ASSERT(copy.values[3].s != decoded.values[3].s);
    TEST_ASSERT(strcmp(copy.values[3].s, "上海") == 0);
    TEST_ASSERT(copy.values[4].s != decoded.values[4].s);
    core_config_doc_free(&copy);
    core_config_doc_free(&decoded);
    core_config_doc_free(&doc);
    return 0;
}

static int test_core_encode_optional_omitted_and_decode_defaults(void)
{
    core_config_setting_t settings[1];
    settings[0] = fixture_string_setting();
    settings[0].has_default = false;
    settings[0].default_string = NULL;
    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, 1, &doc);
    doc.schema_version = 1;
    doc.generation = 0;
    char out[256];
    size_t out_len = 0;
    TEST_ASSERT(core_config_json_encode_core(&doc, settings, 1, out, sizeof out,
                                             &out_len) == ESP_OK);
    TEST_ASSERT(strcmp(out,
        "{\"format\":\"nomi.core-config\",\"format_version\":1,\"schema_version\":1,"
        "\"generation\":0,\"values\":{}}") == 0);
    core_config_doc_t empty;
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)out, strlen(out),
                                             settings, 1, 1, &empty) == ESP_OK);
    TEST_ASSERT(!empty.present[0]);
    core_config_doc_free(&empty);
    doc.present[0] = true;
    doc.values[0].s = "上海";
    TEST_ASSERT(core_config_json_encode_core(&doc, settings, 1, out, sizeof out,
                                             &out_len) == ESP_OK);
    TEST_ASSERT(strstr(out, "\"weather_location_name\":\"上海\"") != NULL);
    core_config_doc_t decoded;
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)out, strlen(out),
                                             settings, 1, 1, &decoded) == ESP_OK);
    TEST_ASSERT(decoded.present[0]);
    TEST_ASSERT(strcmp(decoded.values[0].s, "上海") == 0);
    core_config_doc_free(&decoded);
    core_config_doc_free(&doc);
    return 0;
}

static int test_string_escaping_and_numbers_round_trip(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, 5, &doc);
    doc.schema_version = 1;
    doc.generation = 1;
    doc.values[0].b = false;
    doc.values[1].i = 60;
    doc.values[2].n = -12.5;
    doc.values[3].s = "a\"b\\c\n";
    doc.values[4].s = "en-US";
    char out[256];
    size_t out_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", settings, 5, out,
                                            sizeof out, &out_len) == ESP_OK);
    core_config_doc_t decoded;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)out, out_len, "today",
                                            settings, 5, 1, &decoded) == ESP_OK);
    TEST_ASSERT(decoded.values[0].b == false);
    TEST_ASSERT(decoded.values[1].i == 60);
    TEST_ASSERT(decoded.values[2].n == -12.5);
    TEST_ASSERT(strcmp(decoded.values[3].s, "a\"b\\c\n") == 0);
    TEST_ASSERT(strcmp(decoded.values[4].s, "en-US") == 0);
    core_config_doc_free(&decoded);
    doc.values[2].n = 0.0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", settings, 5, out,
                                            sizeof out, &out_len) == ESP_OK);
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)out, out_len, "today",
                                            settings, 5, 1, &decoded) == ESP_OK);
    TEST_ASSERT(decoded.values[2].n == 0.0);
    core_config_doc_free(&decoded);
    core_config_doc_free(&doc);
    return 0;
}

static int test_decode_field_fallback_and_unknown_keys(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    const char *json =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":5,\"extra\":123,"
        "\"values\":{\"weather_enabled\":\"yes\",\"weather_refresh_minutes\":60,"
        "\"weather_latitude\":91,\"weather_location_name\":[1],"
        "\"language\":\"fr-FR\",\"unknown\":\"x\"}}";
    core_config_doc_t doc;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)json, strlen(json), "today",
                                            settings, 5, 2, &doc) == ESP_OK);
    TEST_ASSERT(doc.generation == 5 && doc.schema_version == 2 && !doc.read_only);
    TEST_ASSERT(doc.values[0].b == true);
    TEST_ASSERT(doc.values[1].i == 60);
    TEST_ASSERT(doc.values[2].n == 22.5);
    TEST_ASSERT(strcmp(doc.values[3].s, "上海") == 0);
    TEST_ASSERT(strcmp(doc.values[4].s, "zh-CN") == 0);
    core_config_doc_free(&doc);
    const char *partial =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":5,"
        "\"values\":{\"weather_enabled\":null,\"language\":\"en-US\"}}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)partial, strlen(partial),
                                            "today", settings, 5, 2, &doc) == ESP_OK);
    TEST_ASSERT(doc.values[0].b == true);
    TEST_ASSERT(doc.values[1].i == 30);
    TEST_ASSERT(strcmp(doc.values[4].s, "en-US") == 0);
    core_config_doc_free(&doc);
    return 0;
}

static int test_decode_rejects_malformed_and_embedded_nul(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    const char *bad[] = {
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}} trailing",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{\"language\":\"zh-CN\","
        "\"language\":\"en-US\"}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{\"weather_location_name\":\"a\\u0000b\"}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}",
        "{\"format_version\":1,\"app_id\":\"today\",\"schema_version\":1,"
        "\"generation\":1,\"values\":{}}",
        "{\"format\":\"nomi.other\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":0,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":0,\"generation\":1,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":-1,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":4294967296,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1.5,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"custom\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":[]}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"generation\":2,\"values\":{}}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        core_config_doc_t doc;
        TEST_ASSERT(core_config_json_decode_app((const uint8_t *)bad[i], strlen(bad[i]),
                                                "today", settings, 5, 1, &doc)
                    == ESP_ERR_NOMI_VALIDATION);
    }
    char raw[256];
    const char *prefix =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,"
        "\"values\":{\"weather_location_name\":\"a";
    const char *suffix = "b\"}}";
    size_t prefix_len = strlen(prefix);
    size_t suffix_len = strlen(suffix);
    memcpy(raw, prefix, prefix_len);
    raw[prefix_len] = '\0';
    memcpy(raw + prefix_len + 1, suffix, suffix_len + 1);
    core_config_doc_t doc;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)raw,
                                            prefix_len + 1 + suffix_len, "today",
                                            settings, 5, 1, &doc)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_decode_versions_read_only_and_old_schema(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    const char *old_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":4,"
        "\"values\":{\"language\":\"en-US\"}}";
    core_config_doc_t doc;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)old_schema,
                                            strlen(old_schema), "today", settings, 5, 2,
                                            &doc) == ESP_OK);
    TEST_ASSERT(!doc.read_only && doc.schema_version == 1 && doc.generation == 4);
    TEST_ASSERT(strcmp(doc.values[4].s, "en-US") == 0);
    TEST_ASSERT(doc.values[1].i == 30);
    core_config_doc_free(&doc);

    const char *higher_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":9,\"generation\":7,"
        "\"values\":{\"language\":\"en-US\",\"weather_refresh_minutes\":60,"
        "\"weather_latitude\":\"invalid\"}}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)higher_schema,
                                            strlen(higher_schema), "today", settings, 5, 2,
                                            &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.schema_version == 9 && doc.generation == 7);
    TEST_ASSERT(strcmp(doc.values[4].s, "en-US") == 0);
    TEST_ASSERT(doc.values[1].i == 60);
    TEST_ASSERT(doc.values[2].n == 22.5);
    core_config_doc_free(&doc);

    const char *higher_format =
        "{\"format\":\"nomi.app-config\",\"format_version\":2,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":8,"
        "\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)higher_format,
                                            strlen(higher_format), "today", settings, 5, 2,
                                            &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.schema_version == 1 && doc.generation == 8);
    TEST_ASSERT(strcmp(doc.values[4].s, "en-US") == 0);
    core_config_doc_free(&doc);

    const char *higher_without_values =
        "{\"format\":\"nomi.app-config\",\"format_version\":2,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":9}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)higher_without_values,
                                            strlen(higher_without_values), "today",
                                            settings, 5, 2, &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.generation == 9);
    TEST_ASSERT(strcmp(doc.values[4].s, "zh-CN") == 0);
    core_config_doc_free(&doc);
    return 0;
}

static int test_size_limits_buffer_and_oversized_documents(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, 5, &doc);
    doc.schema_version = 1;
    doc.generation = 1;
    char out[256];
    size_t full_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", settings, 5, out,
                                            sizeof out, &full_len) == ESP_OK);
    size_t small_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", settings, 5, out, 8,
                                            &small_len) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(small_len == full_len);
    core_config_doc_free(&doc);

    core_config_setting_t many[32];
    char ids[32][8];
    static char long_value[1001];
    memset(long_value, 'a', 1000);
    long_value[1000] = '\0';
    for (size_t i = 0; i < 32; ++i) {
        int written = snprintf(ids[i], sizeof ids[i], "s%02zu", i);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof ids[i]);
        many[i] = fixture_string_setting();
        many[i].id = ids[i];
        many[i].max_length = 1000;
        many[i].default_string = "x";
    }
    core_config_doc_t big;
    core_config_doc_init_defaults(many, 32, &big);
    big.schema_version = 1;
    big.generation = 1;
    for (size_t i = 0; i < 32; ++i) {
        big.values[i].s = long_value;
    }
    static char huge[65536];
    size_t huge_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&big, "today", many, 32, huge, sizeof huge,
                                            &huge_len) == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(core_config_json_encode_core(&big, many, 32, huge, sizeof huge,
                                             &huge_len) == ESP_ERR_NOMI_QUOTA);
    core_config_doc_free(&big);

    /* APP values > 8 KiB with the whole file still <= 16 KiB. */
    core_config_setting_t ten[10];
    char ids10[10][8];
    for (size_t i = 0; i < 10; ++i) {
        int written = snprintf(ids10[i], sizeof ids10[i], "s%02zu", i);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof ids10[i]);
        ten[i] = fixture_string_setting();
        ten[i].id = ids10[i];
        ten[i].max_length = 1000;
        ten[i].default_string = "x";
    }
    cJSON *root = cJSON_CreateObject();
    TEST_ASSERT(root != NULL);
    cJSON_AddStringToObject(root, "format", "nomi.app-config");
    cJSON_AddNumberToObject(root, "format_version", 1);
    cJSON_AddStringToObject(root, "app_id", "today");
    cJSON_AddNumberToObject(root, "schema_version", 1);
    cJSON_AddNumberToObject(root, "generation", 1);
    cJSON *values = cJSON_AddObjectToObject(root, "values");
    for (size_t i = 0; i < 10; ++i) {
        char value[1001];
        memset(value, 'a', 1000);
        value[1000] = '\0';
        cJSON_AddStringToObject(values, ids10[i], value);
    }
    char *printed = cJSON_PrintUnformatted(root);
    TEST_ASSERT(printed != NULL);
    size_t printed_len = strlen(printed);
    TEST_ASSERT(printed_len > 8192 && printed_len < 16384);
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)printed, printed_len,
                                            "today", ten, 10, 1, &doc)
                == ESP_ERR_NOMI_VALIDATION);
    cJSON_free(printed);
    cJSON_Delete(root);

    /* Core blob over 8 KiB is rejected by the codec. */
    root = cJSON_CreateObject();
    TEST_ASSERT(root != NULL);
    cJSON_AddStringToObject(root, "format", "nomi.core-config");
    cJSON_AddNumberToObject(root, "format_version", 1);
    cJSON_AddNumberToObject(root, "schema_version", 1);
    cJSON_AddNumberToObject(root, "generation", 1);
    values = cJSON_AddObjectToObject(root, "values");
    for (size_t i = 0; i < 10; ++i) {
        char value[1001];
        memset(value, 'a', 1000);
        value[1000] = '\0';
        cJSON_AddStringToObject(values, ids10[i], value);
    }
    printed = cJSON_PrintUnformatted(root);
    TEST_ASSERT(printed != NULL);
    printed_len = strlen(printed);
    TEST_ASSERT(printed_len > 8192);
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)printed, printed_len,
                                             ten, 10, 1, &doc)
                == ESP_ERR_NOMI_VALIDATION);
    cJSON_free(printed);
    cJSON_Delete(root);

    /* APP file over 16 KiB is rejected even though each field is valid. */
    root = cJSON_CreateObject();
    TEST_ASSERT(root != NULL);
    cJSON_AddStringToObject(root, "format", "nomi.app-config");
    cJSON_AddNumberToObject(root, "format_version", 1);
    cJSON_AddStringToObject(root, "app_id", "today");
    cJSON_AddNumberToObject(root, "schema_version", 1);
    cJSON_AddNumberToObject(root, "generation", 1);
    values = cJSON_AddObjectToObject(root, "values");
    for (size_t i = 0; i < 32; ++i) {
        char value[1001];
        memset(value, 'a', 1000);
        value[1000] = '\0';
        cJSON_AddStringToObject(values, ids[i], value);
    }
    printed = cJSON_PrintUnformatted(root);
    TEST_ASSERT(printed != NULL);
    printed_len = strlen(printed);
    TEST_ASSERT(printed_len > 16384);
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)printed, printed_len,
                                            "today", many, 32, 1, &doc)
                == ESP_ERR_NOMI_VALIDATION);
    cJSON_free(printed);
    cJSON_Delete(root);
    return 0;
}

static int test_empty_schema_encodes_empty_values(void)
{
    core_config_doc_t doc;
    core_config_doc_init_defaults(NULL, 0, &doc);
    doc.schema_version = 1;
    doc.generation = 1;
    char out[128];
    size_t out_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, "today", NULL, 0, out, sizeof out,
                                            &out_len) == ESP_OK);
    TEST_ASSERT(strcmp(out,
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}}") == 0);
    core_config_doc_free(&doc);
    return 0;
}

static int test_decode_future_version_minimal_headers(void)
{
    core_config_setting_t settings[5];
    make_settings(settings);
    core_config_doc_t doc;
    const char *core_future =
        "{\"format\":\"nomi.core-config\",\"format_version\":2}";
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)core_future,
                                             strlen(core_future), settings, 5, 1,
                                             &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.generation == 0);
    TEST_ASSERT(strcmp(doc.values[4].s, "zh-CN") == 0);
    core_config_doc_free(&doc);
    const char *core_future_values =
        "{\"format\":\"nomi.core-config\",\"format_version\":2,"
        "\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)core_future_values,
                                             strlen(core_future_values), settings, 5, 1,
                                             &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && strcmp(doc.values[4].s, "en-US") == 0);
    core_config_doc_free(&doc);
    const char *core_future_schema =
        "{\"format\":\"nomi.core-config\",\"format_version\":1,"
        "\"schema_version\":2}";
    TEST_ASSERT(core_config_json_decode_core((const uint8_t *)core_future_schema,
                                             strlen(core_future_schema), settings, 5, 1,
                                             &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.generation == 0);
    core_config_doc_free(&doc);

    const char *app_future =
        "{\"format\":\"nomi.app-config\",\"format_version\":2}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)app_future,
                                            strlen(app_future), "today", settings, 5, 2,
                                            &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.generation == 0);
    TEST_ASSERT(strcmp(doc.values[4].s, "zh-CN") == 0);
    core_config_doc_free(&doc);
    const char *app_future_values =
        "{\"format\":\"nomi.app-config\",\"format_version\":2,"
        "\"values\":{\"language\":\"en-US\"}}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)app_future_values,
                                            strlen(app_future_values), "today", settings,
                                            5, 2, &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && strcmp(doc.values[4].s, "en-US") == 0);
    core_config_doc_free(&doc);
    const char *app_future_schema =
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":3}";
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)app_future_schema,
                                            strlen(app_future_schema), "today", settings,
                                            5, 2, &doc) == ESP_OK);
    TEST_ASSERT(doc.read_only && doc.generation == 0);
    core_config_doc_free(&doc);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_encode_app_exact_and_decode_round_trip",
         test_encode_app_exact_and_decode_round_trip},
        {"test_core_encode_optional_omitted_and_decode_defaults",
         test_core_encode_optional_omitted_and_decode_defaults},
        {"test_string_escaping_and_numbers_round_trip",
         test_string_escaping_and_numbers_round_trip},
        {"test_decode_field_fallback_and_unknown_keys",
         test_decode_field_fallback_and_unknown_keys},
        {"test_decode_rejects_malformed_and_embedded_nul",
         test_decode_rejects_malformed_and_embedded_nul},
        {"test_decode_versions_read_only_and_old_schema",
         test_decode_versions_read_only_and_old_schema},
        {"test_size_limits_buffer_and_oversized_documents",
         test_size_limits_buffer_and_oversized_documents},
        {"test_empty_schema_encodes_empty_values",
         test_empty_schema_encodes_empty_values},
        {"test_decode_future_version_minimal_headers",
         test_decode_future_version_minimal_headers},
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
    printf("OK: test_core_config_json\n");
    return 0;
}
