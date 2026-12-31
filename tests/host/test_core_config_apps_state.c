#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_nvs_backend.h"
#include "nomi/config_internal.h"
#include "test_support.h"

static fake_nvs_backend_t nvs;

static char *dup_str(const char *text)
{
    size_t len = strlen(text) + 1;
    char *copy = malloc(len);
    if (copy != NULL) {
        memcpy(copy, text, len);
    }
    return copy;
}

static int configure_core(void)
{
    core_config_config_t config = {.nvs = &nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static int reset_nvs(void)
{
    fake_nvs_init(&nvs);
    return configure_core();
}

static bool seed_state(const char *json)
{
    return fake_nvs_seed(&nvs, "nomi_cfg", "apps", json, strlen(json));
}

static bool state_equals(const char *json)
{
    return fake_nvs_equal(&nvs, "nomi_cfg", "apps", json, strlen(json));
}

static int test_defaults_and_empty_save(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    core_config_apps_state_t state;
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 0);
    TEST_ASSERT(state.current == NULL);
    TEST_ASSERT(state.enabled_count == 0);
    TEST_ASSERT(state.order_count == 0);
    uint32_t generation = 99;
    TEST_ASSERT(core_config_apps_state_save(&state, &generation) == ESP_OK);
    TEST_ASSERT(generation == 1);
    core_config_apps_state_free(&state);
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 1);
    TEST_ASSERT(state.current == NULL);
    TEST_ASSERT(state.enabled_count == 0);
    TEST_ASSERT(state.order_count == 0);
    core_config_apps_state_free(&state);
    return 0;
}

static int set_state_strings(core_config_apps_state_t *state, const char *current)
{
    memset(state, 0, sizeof *state);
    if (current != NULL) {
        state->current = dup_str(current);
        if (state->current == NULL) return 1;
    }
    state->enabled = calloc(2, sizeof *state->enabled);
    if (state->enabled == NULL) return 1;
    state->enabled[0].app_id = dup_str("today");
    state->enabled[1].app_id = dup_str("custom");
    if (state->enabled[0].app_id == NULL || state->enabled[1].app_id == NULL) return 1;
    state->enabled[0].enabled = false;
    state->enabled[1].enabled = true;
    state->enabled_count = 2;
    state->order = calloc(3, sizeof *state->order);
    if (state->order == NULL) return 1;
    state->order[0] = dup_str("custom");
    state->order[1] = dup_str("today");
    state->order[2] = dup_str("nomi");
    if (state->order[0] == NULL || state->order[1] == NULL
        || state->order[2] == NULL) return 1;
    state->order_count = 3;
    return 0;
}

static int test_round_trip_and_generation(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    core_config_apps_state_t state;
    TEST_ASSERT(set_state_strings(&state, "today") == 0);
    uint32_t generation = 0;
    TEST_ASSERT(core_config_apps_state_save(&state, &generation) == ESP_OK);
    TEST_ASSERT(generation == 1);
    core_config_apps_state_free(&state);
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 1);
    TEST_ASSERT(state.current != NULL && strcmp(state.current, "today") == 0);
    TEST_ASSERT(state.enabled_count == 2);
    TEST_ASSERT(strcmp(state.enabled[0].app_id, "today") == 0 && !state.enabled[0].enabled);
    TEST_ASSERT(strcmp(state.enabled[1].app_id, "custom") == 0 && state.enabled[1].enabled);
    TEST_ASSERT(state.order_count == 3);
    TEST_ASSERT(strcmp(state.order[0], "custom") == 0);
    TEST_ASSERT(strcmp(state.order[1], "today") == 0);
    TEST_ASSERT(strcmp(state.order[2], "nomi") == 0);
    TEST_ASSERT(core_config_apps_state_save(&state, &generation) == ESP_OK);
    TEST_ASSERT(generation == 2);
    core_config_apps_state_free(&state);
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 2);
    core_config_apps_state_free(&state);
    return 0;
}

static int test_missing_optional_fields_and_unknown_fields(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    TEST_ASSERT(seed_state("{\"format\":\"nomi.apps-state\",\"format_version\":1}"));
    core_config_apps_state_t state;
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 0 && state.current == NULL);
    TEST_ASSERT(state.enabled_count == 0 && state.order_count == 0);
    core_config_apps_state_free(&state);
    TEST_ASSERT(reset_nvs() == 0);
    TEST_ASSERT(seed_state("{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                           "\"generation\":5,\"future_field\":123,"
                           "\"current\":null,\"enabled\":{},\"order\":[]}"));
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 5 && state.current == NULL);
    TEST_ASSERT(state.enabled_count == 0 && state.order_count == 0);
    core_config_apps_state_free(&state);
    return 0;
}

static int test_invalid_documents_fall_back_to_default_without_write(void)
{
    const char *invalid[] = {
        "{",
        "{\"format\":\"other\",\"format_version\":1}",
        "{\"format\":\"nomi.apps-state\"}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":\"1\"}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":0}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1.5}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"generation\":-1}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"current\":5}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"current\":\"Bad\"}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"enabled\":[]}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"enabled\":{\"today\":1}}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"enabled\":{\"Bad\":true}}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"order\":{}}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"order\":[\"Bad\"]}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"order\":[\"today\",\"today\"]}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
        "\"order\":[\"today\",\"today\"],}",
        "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
        "\"enabled\":{\"today\":true,\"today\":false}}",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        TEST_ASSERT(reset_nvs() == 0);
        TEST_ASSERT(seed_state(invalid[i]));
        core_config_apps_state_t state;
        TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
        TEST_ASSERT(state.generation == 0);
        TEST_ASSERT(state.current == NULL);
        TEST_ASSERT(state.enabled_count == 0);
        TEST_ASSERT(state.order_count == 0);
        core_config_apps_state_free(&state);
        TEST_ASSERT(state_equals(invalid[i]));
    }
    return 0;
}

static int test_high_version_is_read_only(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    const char *future = "{\"format\":\"nomi.apps-state\",\"format_version\":2,"
                         "\"generation\":9,\"current\":\"future\"}";
    TEST_ASSERT(seed_state(future));
    core_config_apps_state_t state;
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(state.generation == 0 && state.current == NULL);
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(state_equals(future));
    core_config_apps_state_free(&state);
    return 0;
}

static int test_validation_and_quota(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    core_config_apps_state_t state;
    TEST_ASSERT(set_state_strings(&state, "today") == 0);
    state.generation = UINT32_MAX;
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_CONFLICT);
    state.generation = 0;
    free(state.order[0]);
    state.order[0] = dup_str("custom");
    state.order[1] = dup_str("custom");
    TEST_ASSERT(state.order[0] != NULL && state.order[1] != NULL);
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_VALIDATION);
    core_config_apps_state_free(&state);

    TEST_ASSERT(set_state_strings(&state, NULL) == 0);
    state.current = dup_str("Bad");
    TEST_ASSERT(state.current != NULL);
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_VALIDATION);
    core_config_apps_state_free(&state);

    TEST_ASSERT(set_state_strings(&state, "today") == 0);
    state.enabled[1].app_id = dup_str("today");
    state.enabled_count = 2;
    free(state.enabled[0].app_id);
    state.enabled[0].app_id = dup_str("today");
    TEST_ASSERT(state.enabled[0].app_id != NULL && state.enabled[1].app_id != NULL);
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_VALIDATION);
    core_config_apps_state_free(&state);

    /* More than 4 KiB serialized state: 300 valid enabled entries. */
    memset(&state, 0, sizeof state);
    state.enabled = calloc(300, sizeof *state.enabled);
    TEST_ASSERT(state.enabled != NULL);
    for (size_t i = 0; i < 300; ++i) {
        char id[32];
        snprintf(id, sizeof id, "app%05zu", i);
        state.enabled[i].app_id = dup_str(id);
        TEST_ASSERT(state.enabled[i].app_id != NULL);
        state.enabled[i].enabled = (i % 2) == 0;
    }
    state.enabled_count = 300;
    TEST_ASSERT(core_config_apps_state_save(&state, NULL) == ESP_ERR_NOMI_QUOTA);
    core_config_apps_state_free(&state);
    TEST_ASSERT(fake_nvs_absent(&nvs, "nomi_cfg", "apps"));
    return 0;
}

static int test_nvs_failure_and_large_blob(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    core_config_apps_state_t state;
    TEST_ASSERT(set_state_strings(&state, "today") == 0);
    uint32_t generation = 77;
    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(core_config_apps_state_save(&state, &generation)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(generation == 77);
    TEST_ASSERT(fake_nvs_absent(&nvs, "nomi_cfg", "apps"));
    nvs.fail_set = ESP_OK;
    core_config_apps_state_free(&state);

    /* A >4 KiB blob is treated as invalid and not overwritten until a
       successful save; load returns defaults. */
    TEST_ASSERT(reset_nvs() == 0);
    char large[5001];
    const char *prefix = "{\"format\":\"nomi.apps-state\",\"format_version\":1,\"pad\":\"";
    memset(large, 'x', sizeof large - 1);
    memcpy(large, prefix, strlen(prefix));
    large[sizeof large - 3] = '"';
    large[sizeof large - 2] = '}';
    large[sizeof large - 1] = '\0';
    TEST_ASSERT(seed_state(large));
    TEST_ASSERT(core_config_apps_state_load(&state) == ESP_OK);
    TEST_ASSERT(state.generation == 0 && state.current == NULL);
    core_config_apps_state_free(&state);
    TEST_ASSERT(state_equals(large));
    return 0;
}

static void dummy_listener(const char *app_id, void *ctx)
{
    (void)app_id;
    (void)ctx;
}

static int test_listener_remove_api(void)
{
    TEST_ASSERT(reset_nvs() == 0);
    TEST_ASSERT(core_config_remove_listener(dummy_listener, NULL)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_add_listener(dummy_listener, NULL) == ESP_OK);
    TEST_ASSERT(core_config_remove_listener(dummy_listener, NULL) == ESP_OK);
    TEST_ASSERT(core_config_remove_listener(dummy_listener, NULL)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_remove_listener(NULL, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_defaults_and_empty_save", test_defaults_and_empty_save},
        {"test_round_trip_and_generation", test_round_trip_and_generation},
        {"test_missing_optional_fields_and_unknown_fields",
         test_missing_optional_fields_and_unknown_fields},
        {"test_invalid_documents_fall_back_to_default_without_write",
         test_invalid_documents_fall_back_to_default_without_write},
        {"test_high_version_is_read_only", test_high_version_is_read_only},
        {"test_validation_and_quota", test_validation_and_quota},
        {"test_nvs_failure_and_large_blob", test_nvs_failure_and_large_blob},
        {"test_listener_remove_api", test_listener_remove_api},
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
    printf("OK: test_core_config_apps_state\n");
    return 0;
}
