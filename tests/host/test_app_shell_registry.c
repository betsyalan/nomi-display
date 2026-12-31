#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "config_fixtures.h"
#include "nomi/app_shell.h"
#include "test_support.h"

static esp_err_t dummy_activate(app_ctx_t *ctx)
{
    (void)ctx;
    return ESP_OK;
}

static void dummy_deactivate(app_ctx_t *ctx)
{
    (void)ctx;
}

static esp_err_t dummy_action(app_action_ctx_t *ctx)
{
    (void)ctx;
    return ESP_OK;
}

static app_descriptor_t valid_descriptor(const char *id)
{
    app_descriptor_t descriptor = {0};
    descriptor.sdk_version = APP_SDK_VERSION;
    descriptor.id = id;
    descriptor.version = "1.0.0";
    descriptor.name_zh = "测试应用";
    descriptor.name_en = "Test App";
    descriptor.default_order = 10;
    descriptor.default_enabled = true;
    descriptor.settings_version = 1;
    descriptor.activate = dummy_activate;
    descriptor.deactivate = dummy_deactivate;
    return descriptor;
}

static int reset_single(const app_descriptor_t *bad, const app_descriptor_t *good)
{
    const app_descriptor_t *list[] = {bad, good};
    TEST_ASSERT(app_registry_reset(list, 2) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 1);
    TEST_ASSERT(app_registry_get(0) == good);
    return 0;
}

static int test_valid_descriptors_and_iteration(void)
{
    app_descriptor_t first = valid_descriptor("alpha");
    app_descriptor_t second = valid_descriptor("beta");
    core_config_setting_t settings[2] = {fixture_bool_setting(),
                                         fixture_int_setting()};
    static const app_action_desc_t actions[] = {
        {.id = "refresh", .title_zh = "刷新", .title_en = "Refresh",
         .handler = dummy_action},
        {.id = "clear_cache", .title_zh = "清除缓存", .title_en = "Clear cache",
         .confirm_zh = "确认清除", .confirm_en = "Confirm clear",
         .handler = dummy_action},
    };
    first.settings_version = 2;
    first.settings = settings;
    first.settings_count = 2;
    first.actions = actions;
    first.actions_count = 2;
    const app_descriptor_t *list[] = {&first, &second};
    TEST_ASSERT(app_registry_reset(list, 2) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 2);
    TEST_ASSERT(app_registry_get(0) == &first);
    TEST_ASSERT(app_registry_get(1) == &second);
    TEST_ASSERT(app_registry_get(2) == NULL);
    TEST_ASSERT(app_registry_reset(NULL, 0) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 0);
    TEST_ASSERT(app_registry_get(0) == NULL);
    TEST_ASSERT(app_registry_reset(NULL, 1) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_invalid_fields_are_skipped(void)
{
    app_descriptor_t good = valid_descriptor("good");
    app_descriptor_t bad;

    bad = valid_descriptor("sdk0");
    bad.sdk_version = 0;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("sdk2");
    bad.sdk_version = APP_SDK_VERSION + 1;
    if (reset_single(&bad, &good) != 0) return 1;

    const char *bad_ids[] = {NULL, "", "Today", "1app", "app-id", "app.id",
                             "a234567890123456789012345"};
    for (size_t i = 0; i < sizeof(bad_ids) / sizeof(bad_ids[0]); ++i) {
        bad = valid_descriptor(bad_ids[i]);
        if (reset_single(&bad, &good) != 0) return 1;
    }
    static const char twenty_four[] = "a23456789012345678901234";
    bad = valid_descriptor(twenty_four);
    const app_descriptor_t *list24[] = {&bad};
    TEST_ASSERT(app_registry_reset(list24, 1) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 1);

    const char *bad_versions[] = {NULL, "", "1.2", "1.2.3.4", "01.2.3",
                                  "1.2.3-rc", "1.a.3", "1.2.3 ", "1..2"};
    for (size_t i = 0; i < sizeof(bad_versions) / sizeof(bad_versions[0]); ++i) {
        bad = valid_descriptor("version");
        bad.version = bad_versions[i];
        if (reset_single(&bad, &good) != 0) return 1;
    }

    bad = valid_descriptor("noname");
    bad.name_zh = NULL;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("noname");
    bad.name_en = "";
    if (reset_single(&bad, &good) != 0) return 1;
    char long_name[98];
    memset(long_name, 'a', 97);
    long_name[97] = '\0';
    bad = valid_descriptor("longname");
    bad.name_en = long_name;
    if (reset_single(&bad, &good) != 0) return 1;
    char ok_name[97];
    memset(ok_name, 'a', 96);
    ok_name[96] = '\0';
    bad = valid_descriptor("okname");
    bad.name_en = ok_name;
    const app_descriptor_t *list_name[] = {&bad};
    TEST_ASSERT(app_registry_reset(list_name, 1) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 1);
    bad = valid_descriptor("badutf8");
    bad.name_zh = "\xFF";
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badutf8");
    bad.name_zh = "\xE4\xB8";
    if (reset_single(&bad, &good) != 0) return 1;

    bad = valid_descriptor("v0");
    bad.settings_version = 0;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("nullsettings");
    bad.settings_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("toomanysettings");
    core_config_setting_t too_many[33] = {0};
    for (size_t i = 0; i < 33; ++i) {
        too_many[i] = fixture_bool_setting();
        char id[16];
        snprintf(id, sizeof id, "field_%02zu", i);
        static char ids[33][16];
        memcpy(ids[i], id, strlen(id) + 1);
        too_many[i].id = ids[i];
    }
    bad.settings = too_many;
    bad.settings_count = 33;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badsetting");
    core_config_setting_t invalid_setting = fixture_bool_setting();
    invalid_setting.has_default = false;
    bad.settings = &invalid_setting;
    bad.settings_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badsetting");
    core_config_setting_t out_of_range = fixture_int_setting();
    out_of_range.default_int = 999;
    bad.settings = &out_of_range;
    bad.settings_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;

    bad = valid_descriptor("noactivate");
    bad.activate = NULL;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("nodeactivate");
    bad.deactivate = NULL;
    if (reset_single(&bad, &good) != 0) return 1;

    bad = valid_descriptor("nullactions");
    bad.actions_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("tooManyActions");
    bad.id = "toomanyactions";
    app_action_desc_t actions9[9] = {0};
    for (size_t i = 0; i < 9; ++i) {
        actions9[i].id = "refresh";
        actions9[i].title_zh = "刷新";
        actions9[i].title_en = "Refresh";
        actions9[i].handler = dummy_action;
    }
    bad.actions = actions9;
    bad.actions_count = 9;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badaction");
    app_action_desc_t bad_action = {
        .id = "refresh", .title_zh = "刷新", .title_en = "Refresh",
        .handler = NULL,
    };
    bad.actions = &bad_action;
    bad.actions_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badaction");
    bad_action.handler = dummy_action;
    bad_action.id = "Bad";
    bad.actions = &bad_action;
    bad.actions_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("badaction");
    bad_action.id = "refresh";
    bad_action.title_zh = "";
    bad.actions = &bad_action;
    bad.actions_count = 1;
    if (reset_single(&bad, &good) != 0) return 1;
    bad = valid_descriptor("dupaction");
    app_action_desc_t dup_actions[2] = {
        {.id = "refresh", .title_zh = "刷新", .title_en = "Refresh",
         .handler = dummy_action},
        {.id = "refresh", .title_zh = "刷新", .title_en = "Refresh",
         .handler = dummy_action},
    };
    bad.actions = dup_actions;
    bad.actions_count = 2;
    if (reset_single(&bad, &good) != 0) return 1;
    return 0;
}

static int test_duplicate_ids_keep_first(void)
{
    app_descriptor_t first = valid_descriptor("dup");
    app_descriptor_t second = valid_descriptor("dup");
    app_descriptor_t other = valid_descriptor("other");
    const app_descriptor_t *list[] = {&first, &second, &other};
    TEST_ASSERT(app_registry_reset(list, 3) == ESP_OK);
    TEST_ASSERT(app_registry_count() == 2);
    TEST_ASSERT(app_registry_get(0) == &first);
    TEST_ASSERT(app_registry_get(1) == &other);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_valid_descriptors_and_iteration", test_valid_descriptors_and_iteration},
        {"test_invalid_fields_are_skipped", test_invalid_fields_are_skipped},
        {"test_duplicate_ids_keep_first", test_duplicate_ids_keep_first},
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
    printf("OK: test_app_shell_registry\n");
    return 0;
}
