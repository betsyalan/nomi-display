#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_sdk.h"
#include "config_fixtures.h"
#include "fake_nvs_backend.h"
#include "fake_storage_backend.h"
#include "fake_ui_port.h"
#include "nomi/app_ctx_internal.h"
#include "nomi/app_shell.h"
#include "nomi/config_internal.h"
#include "nomi/storage_internal.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"
#include "test_support.h"

static fake_nvs_backend_t nvs;
static fake_storage_backend_t fake;
static uint8_t storage_work_buf[CORE_STORAGE_APP_FILE_MAX];
static core_config_setting_t app_settings[2];
static app_descriptor_t descriptors[2];

typedef struct {
    const char *id;
    int activate_calls;
    int deactivate_calls;
    esp_err_t activate_result;
} test_app_t;

static test_app_t test_apps[2];

static test_app_t *state_for_id(const char *id)
{
    for (size_t i = 0; i < sizeof test_apps / sizeof test_apps[0]; ++i) {
        if (test_apps[i].id != NULL && strcmp(test_apps[i].id, id) == 0) {
            return &test_apps[i];
        }
    }
    return NULL;
}

static esp_err_t test_activate(app_ctx_t *ctx)
{
    test_app_t *app = state_for_id(app_ctx_app_id(ctx));
    if (app == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    app->activate_calls += 1;
    return app->activate_result;
}

static void test_deactivate(app_ctx_t *ctx)
{
    test_app_t *app = state_for_id(app_ctx_app_id(ctx));
    if (app != NULL) {
        app->deactivate_calls += 1;
    }
}

static bool all_registered(const char *app_id, void *ctx)
{
    (void)app_id;
    (void)ctx;
    return true;
}

static int configure_backends(void)
{
    fake_storage_set_free_space(&fake, 3u * 1024u * 1024u);
    core_storage_config_t storage = {
        .backend = &fake.backend,
        .work_buf = storage_work_buf,
        .work_buf_size = sizeof storage_work_buf,
        .app_registered = all_registered,
    };
    if (core_storage_configure(&storage) != ESP_OK) {
        return 1;
    }
    core_config_config_t config = {.nvs = &nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static void setup_descriptors(void)
{
    static const char *ids[2] = {"alpha", "beta"};
    app_settings[0] = fixture_bool_setting();
    app_settings[1] = fixture_int_setting();
    for (size_t i = 0; i < 2; ++i) {
        memset(&descriptors[i], 0, sizeof descriptors[i]);
        descriptors[i].sdk_version = APP_SDK_VERSION;
        descriptors[i].id = ids[i];
        descriptors[i].version = "1.0.0";
        descriptors[i].name_zh = "测试";
        descriptors[i].name_en = "Test";
        descriptors[i].default_order = (int)i;
        descriptors[i].default_enabled = true;
        descriptors[i].settings_version = 1;
        descriptors[i].settings = app_settings;
        descriptors[i].settings_count = 2;
        descriptors[i].activate = test_activate;
        descriptors[i].deactivate = test_deactivate;
    }
}

static void reset_test_apps(void)
{
    memset(test_apps, 0, sizeof test_apps);
    for (size_t i = 0; i < 2; ++i) {
        test_apps[i].id = descriptors[i].id;
        test_apps[i].activate_result = ESP_OK;
    }
}

static int fresh_runtime(void)
{
    (void)app_shell_show_launcher();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    fake_nvs_init(&nvs);
    fake_storage_init(&fake);
    setup_descriptors();
    reset_test_apps();
    return configure_backends();
}

static int shell_start_all(void)
{
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 2};
    if (app_shell_configure(&config) != ESP_OK) {
        return 1;
    }
    return app_shell_start() == ESP_OK ? 0 : 1;
}

static int read_saved_state(core_config_apps_state_t *state)
{
    return core_config_apps_state_load(state) == ESP_OK ? 0 : 1;
}

static int saved_current_is(const char *expected)
{
    core_config_apps_state_t saved;
    if (read_saved_state(&saved) != 0) {
        return 0;
    }
    bool same = false;
    if (expected == NULL) {
        same = saved.current == NULL;
    } else {
        same = saved.current != NULL && strcmp(saved.current, expected) == 0;
    }
    core_config_apps_state_free(&saved);
    return same ? 1 : 0;
}

static bool roots_balanced(void)
{
    return fake_ui_port_root_create_count()
           == fake_ui_port_root_destroy_count();
}

static bool roots_with_one_active(void)
{
    return fake_ui_port_root_create_count()
           == fake_ui_port_root_destroy_count() + 1;
}

static int test_start_without_current_shows_launcher_and_no_auto_activation(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_return_app_id() == NULL);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
    TEST_ASSERT(state_for_id("alpha")->activate_calls == 0);
    TEST_ASSERT(state_for_id("beta")->activate_calls == 0);
    TEST_ASSERT(saved_current_is(NULL));
    TEST_ASSERT(roots_balanced());
    return 0;
}

static int test_show_system_page_deactivates_and_records_origin(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(roots_with_one_active());

    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "alpha") == 0);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_APP);
    TEST_ASSERT(roots_balanced());
    TEST_ASSERT(saved_current_is("alpha"));

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "alpha") == 0);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);

    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_LAUNCHER);
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "alpha") == 0);
    TEST_ASSERT(roots_balanced());
    return 0;
}

static int test_system_back_reactivates_target_or_falls_back(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);

    TEST_ASSERT(app_shell_system_back() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(alpha->activate_calls == 2);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(app_shell_return_app_id() == NULL);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
    TEST_ASSERT(roots_with_one_active());

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_LAUNCHER);
    int activations = alpha->activate_calls;
    TEST_ASSERT(app_shell_system_back() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(alpha->activate_calls == activations);
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "alpha") == 0);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);

    TEST_ASSERT(app_shell_system_back() == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_launcher_and_system_keep_current_and_return_target_in_ram(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(saved_current_is("alpha"));
    TEST_ASSERT(app_shell_return_app_id() == NULL);

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(saved_current_is("alpha"));
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "alpha") == 0);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(saved_current_is("alpha"));
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);

    TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
    TEST_ASSERT(app_shell_active() == &descriptors[1]);
    TEST_ASSERT(app_shell_return_app_id() == NULL);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
    TEST_ASSERT(saved_current_is("beta"));

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(app_shell_return_app_id() != NULL
                && strcmp(app_shell_return_app_id(), "beta") == 0);
    TEST_ASSERT(saved_current_is("beta"));
    return 0;
}

static int test_disable_return_target_or_all_apps(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    int activations = alpha->activate_calls;

    TEST_ASSERT(app_shell_set_enabled("alpha", false) == ESP_OK);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_DISABLED);
    TEST_ASSERT(app_shell_return_app_id() == NULL);
    TEST_ASSERT(saved_current_is(NULL));
    TEST_ASSERT(app_shell_system_back() == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(alpha->activate_calls == activations);
    TEST_ASSERT(app_shell_return_app_id() == NULL);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
    TEST_ASSERT(roots_balanced());

    TEST_ASSERT(app_shell_set_enabled("beta", false) == ESP_OK);
    TEST_ASSERT(app_shell_visible_count() == 0);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
    TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_LAUNCHER);
    TEST_ASSERT(app_shell_system_back() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    return 0;
}

static int test_repeated_launcher_system_navigation_cycles(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");

    for (int i = 0; i < 50; ++i) {
        TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_active() == &descriptors[0]);
        TEST_ASSERT(app_shell_return_app_id() == NULL);
        TEST_ASSERT(roots_with_one_active());

        TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
        TEST_ASSERT(app_shell_active() == NULL);
        TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_APP);
        TEST_ASSERT(app_shell_return_app_id() != NULL
                    && strcmp(app_shell_return_app_id(), "alpha") == 0);
        TEST_ASSERT(roots_balanced());

        TEST_ASSERT(app_shell_system_back() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_active() == &descriptors[0]);
        TEST_ASSERT(app_shell_return_app_id() == NULL);
        TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
        TEST_ASSERT(roots_with_one_active());

        TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
        TEST_ASSERT(app_shell_return_app_id() != NULL
                    && strcmp(app_shell_return_app_id(), "alpha") == 0);
        TEST_ASSERT(roots_balanced());

        TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
        TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_LAUNCHER);
        TEST_ASSERT(roots_balanced());

        TEST_ASSERT(app_shell_system_back() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
        TEST_ASSERT(app_shell_return_app_id() != NULL
                    && strcmp(app_shell_return_app_id(), "alpha") == 0);
        TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
        TEST_ASSERT(roots_balanced());

        TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_active() == &descriptors[1]);
        TEST_ASSERT(app_shell_return_app_id() == NULL);
        TEST_ASSERT(roots_with_one_active());

        TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
        TEST_ASSERT(app_shell_return_app_id() != NULL
                    && strcmp(app_shell_return_app_id(), "beta") == 0);
        TEST_ASSERT(roots_balanced());

        TEST_ASSERT(alpha->activate_calls == 2 * (i + 1));
        TEST_ASSERT(alpha->deactivate_calls == 2 * (i + 1));
        TEST_ASSERT(beta->activate_calls == i + 1);
        TEST_ASSERT(beta->deactivate_calls == i + 1);
    }
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_start_without_current_shows_launcher_and_no_auto_activation",
         test_start_without_current_shows_launcher_and_no_auto_activation},
        {"test_show_system_page_deactivates_and_records_origin",
         test_show_system_page_deactivates_and_records_origin},
        {"test_system_back_reactivates_target_or_falls_back",
         test_system_back_reactivates_target_or_falls_back},
        {"test_launcher_and_system_keep_current_and_return_target_in_ram",
         test_launcher_and_system_keep_current_and_return_target_in_ram},
        {"test_disable_return_target_or_all_apps",
         test_disable_return_target_or_all_apps},
        {"test_repeated_launcher_system_navigation_cycles",
         test_repeated_launcher_system_navigation_cycles},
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
    printf("OK: test_app_shell_navigation\n");
    return 0;
}
