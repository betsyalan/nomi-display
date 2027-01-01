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
static app_descriptor_t descriptors[3];

typedef struct {
    const char *id;
    int activate_calls;
    int deactivate_calls;
    int on_config_calls;
    esp_err_t activate_result;
    int last_activate_state;
    int last_deactivate_state;
    int last_on_config_state;
    bool ctx_id_ok;
    bool partial_init;
    int activate_order;
    int deactivate_order;
    app_ctx_t *ctx;
    core_ui_scope_t *scope;
    lv_obj_t *root;
    lv_obj_t *root_at_deactivate;
    lv_obj_t *root_at_on_config;
} test_app_t;

static test_app_t test_apps[3];
static int event_order;

static test_app_t *state_for_id(const char *id)
{
    for (size_t i = 0; i < sizeof(test_apps) / sizeof(test_apps[0]); ++i) {
        if (test_apps[i].id != NULL && strcmp(test_apps[i].id, id) == 0) {
            return &test_apps[i];
        }
    }
    return NULL;
}

static esp_err_t test_activate(app_ctx_t *ctx)
{
    const char *id = app_ctx_app_id(ctx);
    test_app_t *app = state_for_id(id);
    if (app == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    app->ctx_id_ok = id != NULL && strcmp(id, app->id) == 0;
    app->last_activate_state = (int)app_shell_app_state(id);
    app->activate_order = ++event_order;
    app->activate_calls += 1;
    app->partial_init = true;
    app->ctx = ctx;
    app->scope = ctx->scope;
    app->root = app_ctx_root(ctx);
    return app->activate_result;
}

static void test_deactivate(app_ctx_t *ctx)
{
    const char *id = app_ctx_app_id(ctx);
    test_app_t *app = state_for_id(id);
    if (app == NULL) {
        return;
    }
    app->ctx_id_ok = id != NULL && strcmp(id, app->id) == 0;
    app->last_deactivate_state = (int)app_shell_app_state(id);
    app->deactivate_order = ++event_order;
    app->deactivate_calls += 1;
    app->partial_init = false;
    app->root_at_deactivate = app_ctx_root(ctx);
}

static void test_on_config(app_ctx_t *ctx)
{
    const char *id = app_ctx_app_id(ctx);
    test_app_t *app = state_for_id(id);
    if (app == NULL) {
        return;
    }
    app->ctx_id_ok = id != NULL && strcmp(id, app->id) == 0;
    app->last_on_config_state = (int)app_shell_app_state(id);
    app->on_config_calls += 1;
    app->root_at_on_config = app_ctx_root(ctx);
}

static bool all_registered(const char *app_id, void *ctx)
{
    (void)ctx;
    return app_id != NULL;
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
    static const char *ids[3] = {"alpha", "beta", "gamma"};
    app_settings[0] = fixture_bool_setting();
    app_settings[1] = fixture_int_setting();
    for (size_t i = 0; i < 3; ++i) {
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
        descriptors[i].on_config = i == 2 ? NULL : test_on_config;
    }
}

static void reset_test_apps(void)
{
    memset(test_apps, 0, sizeof test_apps);
    for (size_t i = 0; i < 3; ++i) {
        test_apps[i].id = descriptors[i].id;
        test_apps[i].activate_result = ESP_OK;
    }
    event_order = 0;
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
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1], &descriptors[2]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 3};
    if (app_shell_configure(&config) != ESP_OK) {
        return 1;
    }
    return app_shell_start() == ESP_OK ? 0 : 1;
}

static int read_saved_state(core_config_apps_state_t *state)
{
    return core_config_apps_state_load(state) == ESP_OK ? 0 : 1;
}

static int saved_state_is(const char *expected_current,
                          uint32_t expected_generation)
{
    core_config_apps_state_t saved;
    if (read_saved_state(&saved) != 0) {
        return 1;
    }
    bool current_matches =
        (saved.current == NULL && expected_current == NULL)
        || (saved.current != NULL && expected_current != NULL
            && strcmp(saved.current, expected_current) == 0);
    bool matches = current_matches && saved.generation == expected_generation;
    core_config_apps_state_free(&saved);
    return matches ? 0 : 1;
}

static int test_activation_switch_and_launcher(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_app_state("gamma") == APP_STATE_INACTIVE);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    TEST_ASSERT(alpha->activate_calls == 1);
    TEST_ASSERT(alpha->last_activate_state == APP_STATE_ACTIVATING);
    TEST_ASSERT(alpha->ctx_id_ok);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    TEST_ASSERT(saved.generation == 1);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 1);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.generation == 1);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->last_deactivate_state == APP_STATE_DEACTIVATING);
    TEST_ASSERT(alpha->deactivate_order > alpha->activate_order);
    TEST_ASSERT(alpha->deactivate_order < beta->activate_order);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[1]);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "beta") == 0);
    TEST_ASSERT(saved.generation == 2);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(beta->deactivate_calls == 1);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "beta") == 0);
    TEST_ASSERT(saved.generation == 2);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 2);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    TEST_ASSERT(saved.generation == 3);
    core_config_apps_state_free(&saved);
    return 0;
}

static int test_activation_failure_and_switch_failure(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    alpha->activate_result = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(shell_start_all() == 0);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(alpha->activate_calls == 1);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->last_deactivate_state == APP_STATE_DEACTIVATING);
    TEST_ASSERT(!alpha->partial_init);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_FAILED);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->scope == NULL);
    TEST_ASSERT(alpha->scope != NULL);
    TEST_ASSERT(alpha->root != NULL);
    TEST_ASSERT(alpha->root_at_deactivate == alpha->root);
    TEST_ASSERT(alpha->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);
    TEST_ASSERT(fake_ui_port_root_create_count() == 1);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 1);
    TEST_ASSERT(core_ui_scope_process(alpha->scope) == ESP_ERR_NOMI_NOT_READY);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 0);
    core_config_apps_state_free(&saved);

    alpha->activate_result = ESP_OK;
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 2);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);

    beta->activate_result = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(app_shell_activate("beta") == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(alpha->deactivate_calls == 2);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
    TEST_ASSERT(beta->activate_calls == 1);
    TEST_ASSERT(beta->deactivate_calls == 1);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_FAILED);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(beta->root != NULL);
    TEST_ASSERT(beta->root_at_deactivate == beta->root);
    TEST_ASSERT(beta->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(beta->ctx) == NULL);
    TEST_ASSERT(fake_ui_port_root_create_count() == 3);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 3);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 2);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(app_shell_activate(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_activate("ghost") == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_activation_root_lifecycle(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    TEST_ASSERT(fake_ui_port_root_create_count() == 0);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 0);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(fake_ui_port_root_create_count() == 1);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 0);
    TEST_ASSERT(alpha->root != NULL);
    TEST_ASSERT(alpha->root == fake_ui_port_last_root());
    TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->root == alpha->root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    lv_obj_t *alpha_root = alpha->root;

    core_config_value_t bool_value = {
        .id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &bool_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    TEST_ASSERT(alpha->root_at_on_config == alpha_root);

    TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->root_at_deactivate == alpha_root);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 1);
    TEST_ASSERT(beta->root != NULL && beta->root != alpha_root);
    TEST_ASSERT(fake_ui_port_root_create_count() == 2);
    lv_obj_t *beta_root = beta->root;

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(beta->root_at_deactivate == beta_root);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 2);
    TEST_ASSERT(beta->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(beta->ctx) == NULL);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->root != NULL && alpha->root != alpha_root);
    lv_obj_t *third_root = alpha->root;
    TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 3);
    TEST_ASSERT(alpha->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->root != NULL && alpha->root != third_root);
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1],
                                      &descriptors[2]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 3};
    TEST_ASSERT(app_shell_configure(&config) == ESP_OK);
    TEST_ASSERT(fake_ui_port_root_create_count() == 4);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 4);
    TEST_ASSERT(alpha->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);

    TEST_ASSERT(app_shell_start() == ESP_OK);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(alpha->root != NULL && alpha->root != third_root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    TEST_ASSERT(fake_ui_port_root_create_count() == 5);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 4);
    return 0;
}

static int test_root_create_failure(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    fake_ui_port_set_root_create_fail(true);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_ERR_NO_MEM);
    TEST_ASSERT(alpha->activate_calls == 0);
    TEST_ASSERT(alpha->deactivate_calls == 0);
    TEST_ASSERT(alpha->ctx == NULL);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_FAILED);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(fake_ui_port_root_create_count() == 1);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 0);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 0);
    core_config_apps_state_free(&saved);

    fake_ui_port_set_root_create_fail(false);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 1);
    TEST_ASSERT(alpha->root != NULL);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    return 0;
}

static int test_current_recovery_and_invalid_current(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 1);

    TEST_ASSERT(configure_backends() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(alpha->activate_calls == 2);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    TEST_ASSERT(saved.generation == 1);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(fake_nvs_seed(&nvs, "nomi_cfg", "apps",
                              "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                              "\"generation\":3,\"current\":\"beta\","
                              "\"enabled\":{\"beta\":false},\"order\":[]}",
                              strlen("{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                                     "\"generation\":3,\"current\":\"beta\","
                                     "\"enabled\":{\"beta\":false},\"order\":[]}")));
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_DISABLED);
    TEST_ASSERT(beta->activate_calls == 0);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 4);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_activate("beta") == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(alpha->activate_calls == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);

    TEST_ASSERT(fresh_runtime() == 0);
    alpha = state_for_id("alpha");
    beta = state_for_id("beta");
    alpha->activate_result = ESP_ERR_NOMI_STORAGE_IO;
    const char *seed = "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                       "\"generation\":5,\"current\":\"alpha\"}";
    TEST_ASSERT(fake_nvs_seed(&nvs, "nomi_cfg", "apps", seed, strlen(seed)));
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(alpha->activate_calls == 1);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_FAILED);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 6);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(beta->activate_calls == 0);
    return 0;
}

static int test_on_config_dispatch(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    test_app_t *gamma = state_for_id("gamma");
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    core_config_value_t bool_value = {
        .id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &bool_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    TEST_ASSERT(alpha->last_on_config_state == APP_STATE_ACTIVE);
    TEST_ASSERT(alpha->ctx_id_ok);
    TEST_ASSERT(beta->on_config_calls == 0);

    TEST_ASSERT(core_config_app_patch("beta", 1, false, 0, &bool_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(beta->on_config_calls == 0);
    TEST_ASSERT(alpha->on_config_calls == 1);

    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, NULL, 0, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    TEST_ASSERT(core_config_app_patch("alpha", 99, false, 0, &bool_value, 1, &result)
                == ESP_ERR_NOMI_SCHEMA_VERSION);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);

    core_config_value_t core_value = {
        .id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "en-US"};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &core_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    TEST_ASSERT(beta->on_config_calls == 0);

    TEST_ASSERT(app_shell_activate("gamma") == ESP_OK);
    TEST_ASSERT(core_config_app_patch("gamma", 1, false, 0, &bool_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(gamma->on_config_calls == 0);

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &bool_value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    return 0;
}

static int test_bad_inputs_and_unconfigured(void)
{
    TEST_ASSERT(app_shell_configure(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_start() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(app_shell_show_launcher() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_app_state(NULL) == APP_STATE_UNKNOWN);
    TEST_ASSERT(app_shell_app_state("ghost") == APP_STATE_UNKNOWN);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_activate("ghost") == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    return 0;
}

static int test_configure_while_active_and_repeat_start(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 1);
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1],
                                      &descriptors[2]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 3};
    TEST_ASSERT(app_shell_configure(&config) == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->last_deactivate_state == APP_STATE_DEACTIVATING);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_NONE);
    TEST_ASSERT(app_shell_start() == ESP_OK);
    TEST_ASSERT(alpha->activate_calls == 2);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    core_config_value_t value = {
        .id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    return 0;
}

static int test_start_failure_retry(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    test_app_t *alpha = state_for_id("alpha");
    const char *seed = "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                       "\"generation\":3,\"current\":\"beta\","
                       "\"enabled\":{\"beta\":false},\"order\":[]}";
    TEST_ASSERT(fake_nvs_seed(&nvs, "nomi_cfg", "apps", seed, strlen(seed)));
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1],
                                      &descriptors[2]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 3};
    TEST_ASSERT(app_shell_configure(&config) == ESP_OK);
    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(app_shell_start() == ESP_ERR_NOMI_STORAGE_FULL);
    nvs.fail_set = ESP_OK;
    TEST_ASSERT(app_shell_start() == ESP_OK);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_DISABLED);
    TEST_ASSERT(app_shell_visible_count() == 2);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved_state(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 4);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    core_config_value_t value = {
        .id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    return 0;
}

typedef struct {
    int calls;
} ui_counter_t;

static void count_ui_callback(void *arg)
{
    ui_counter_t *counter = arg;
    counter->calls += 1;
}

static int test_scope_lifecycle_and_post_ui(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(alpha->ctx != NULL && alpha->scope != NULL);
    TEST_ASSERT(alpha->ctx->scope == alpha->scope);
    TEST_ASSERT(alpha->root != NULL && alpha->ctx->root == alpha->root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    lv_obj_t *old_root = alpha->root;
    core_ui_scope_t *old_scope = alpha->scope;
    ui_counter_t counter = {0};
    TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback, &counter) == ESP_OK);
    TEST_ASSERT(counter.calls == 0);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(counter.calls == 1);
    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(alpha->ctx->scope == NULL);
    TEST_ASSERT(alpha->ctx->root == NULL);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);
    TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback, &counter)
                == ESP_ERR_NOMI_VALIDATION);
    app_ctx_t stale_ctx = {.app_id = "alpha", .scope = old_scope};
    TEST_ASSERT(app_post_ui(&stale_ctx, count_ui_callback, &counter)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_ui_scope_process(old_scope) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(counter.calls == 1);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->ctx->scope == alpha->scope);
    TEST_ASSERT(alpha->scope != NULL);
    TEST_ASSERT(alpha->ctx->root == alpha->root);
    TEST_ASSERT(alpha->root != NULL && alpha->root != old_root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    core_ui_scope_t *new_scope = alpha->scope;
    TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback, &counter) == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(counter.calls == 2);
    TEST_ASSERT(app_post_ui(&stale_ctx, count_ui_callback, &counter)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_ui_scope_process(old_scope) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(counter.calls == 2);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(alpha->ctx->scope == new_scope);
    return 0;
}

static int test_on_config_scope_pending_and_coalesce(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->scope != NULL);
    ui_counter_t dummy = {0};
    for (size_t i = 0; i < CORE_UI_SCOPE_QUEUE_DEPTH; ++i) {
        TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback, &dummy) == ESP_OK);
    }
    core_config_value_t value = {
        .id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false};
    core_config_patch_result_t result = {0};
    fake_ui_port_set_ui_task(false);
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &value, 1, &result)
                == ESP_OK);
    fake_ui_port_set_ui_task(true);
    TEST_ASSERT(alpha->on_config_calls == 0);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(dummy.calls == (int)CORE_UI_SCOPE_QUEUE_DEPTH);
    TEST_ASSERT(alpha->on_config_calls == 1);

    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &value, 1, &result)
                == ESP_OK);
    value.b = true;
    TEST_ASSERT(core_config_app_patch("alpha", 1, false, 0, &value, 1, &result)
                == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 1);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(alpha->on_config_calls == 2);

    ui_counter_t discarded = {0};
    TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback, &discarded) == ESP_OK);
    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(app_shell_process_ui() == ESP_OK);
    TEST_ASSERT(discarded.calls == 0);
    return 0;
}

static int test_repeated_activation_cycles(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    TEST_ASSERT(alpha != NULL && beta != NULL);
    uint32_t generation = 0;
    int alpha_activations = 0;
    int alpha_deactivations = 0;
    int beta_activations = 0;
    int beta_deactivations = 0;
    TEST_ASSERT(saved_state_is(NULL, generation) == 0);

    for (int i = 0; i < 50; ++i) {
        TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
        if (i > 0) {
            beta_deactivations += 1;
            TEST_ASSERT(beta->deactivate_calls == beta_deactivations);
        }
        TEST_ASSERT(app_shell_active() == NULL);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
        TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count());
        TEST_ASSERT(saved_state_is(i == 0 ? NULL : "beta", generation) == 0);

        TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
        generation += 1;
        alpha_activations += 1;
        TEST_ASSERT(alpha->activate_calls == alpha_activations);
        TEST_ASSERT(app_shell_active() == &descriptors[0]);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
        TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
        TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->scope == alpha->scope);
        TEST_ASSERT(alpha->root != NULL && alpha->ctx->root == alpha->root);
        TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count() + 1);
        TEST_ASSERT(saved_state_is("alpha", generation) == 0);
        core_ui_scope_t *alpha_scope = alpha->scope;
        ui_counter_t discarded_system = {0};
        TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback,
                                &discarded_system) == ESP_OK);

        TEST_ASSERT(app_shell_show_system_page() == ESP_OK);
        alpha_deactivations += 1;
        TEST_ASSERT(alpha->deactivate_calls == alpha_deactivations);
        TEST_ASSERT(app_shell_active() == NULL);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_SYSTEM);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
        TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
        TEST_ASSERT(alpha->ctx->scope == NULL);
        TEST_ASSERT(alpha->ctx->root == NULL);
        TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);
        TEST_ASSERT(core_ui_scope_process(alpha_scope)
                    == ESP_ERR_NOMI_NOT_READY);
        TEST_ASSERT(app_shell_process_ui() == ESP_OK);
        TEST_ASSERT(discarded_system.calls == 0);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count());
        TEST_ASSERT(saved_state_is("alpha", generation) == 0);

        TEST_ASSERT(app_shell_system_back() == ESP_OK);
        alpha_activations += 1;
        TEST_ASSERT(alpha->activate_calls == alpha_activations);
        TEST_ASSERT(app_shell_active() == &descriptors[0]);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_return_app_id() == NULL);
        TEST_ASSERT(app_shell_system_origin() == APP_SHELL_SYSTEM_ORIGIN_NONE);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
        TEST_ASSERT(alpha->root != NULL
                    && alpha->ctx->root == alpha->root);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count() + 1);
        TEST_ASSERT(saved_state_is("alpha", generation) == 0);
        core_ui_scope_t *reactivated_scope = alpha->scope;
        ui_counter_t discarded_switch = {0};
        TEST_ASSERT(app_post_ui(alpha->ctx, count_ui_callback,
                                &discarded_switch) == ESP_OK);

        TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
        alpha_deactivations += 1;
        beta_activations += 1;
        generation += 1;
        TEST_ASSERT(alpha->deactivate_calls == alpha_deactivations);
        TEST_ASSERT(beta->activate_calls == beta_activations);
        TEST_ASSERT(app_shell_active() == &descriptors[1]);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
        TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_ACTIVE);
        TEST_ASSERT(core_ui_scope_process(reactivated_scope)
                    == ESP_ERR_NOMI_NOT_READY);
        TEST_ASSERT(app_shell_process_ui() == ESP_OK);
        TEST_ASSERT(discarded_switch.calls == 0);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count() + 1);
        TEST_ASSERT(saved_state_is("beta", generation) == 0);
    }

    /* A failed activation clears persisted current per ADR-0004, so that
       write also increments the apps-state generation counter. */
    for (int i = 0; i < 10; ++i) {
        TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
        beta_deactivations += 1;
        TEST_ASSERT(beta->deactivate_calls == beta_deactivations);
        TEST_ASSERT(app_shell_active() == NULL);
        TEST_ASSERT(saved_state_is("beta", generation) == 0);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count());

        alpha->activate_result = ESP_ERR_NOMI_STORAGE_IO;
        TEST_ASSERT(app_shell_activate("alpha") == ESP_ERR_NOMI_STORAGE_IO);
        alpha_activations += 1;
        alpha_deactivations += 1;
        generation += 1;
        TEST_ASSERT(alpha->activate_calls == alpha_activations);
        TEST_ASSERT(alpha->deactivate_calls == alpha_deactivations);
        TEST_ASSERT(app_shell_active() == NULL);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_FAILED);
        TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->scope == NULL);
        TEST_ASSERT(alpha->ctx->root == NULL);
        TEST_ASSERT(app_ctx_root(alpha->ctx) == NULL);
        TEST_ASSERT(core_ui_scope_process(alpha->scope)
                    == ESP_ERR_NOMI_NOT_READY);
        TEST_ASSERT(app_shell_process_ui() == ESP_OK);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count());
        TEST_ASSERT(saved_state_is(NULL, generation) == 0);

        alpha->activate_result = ESP_OK;
        TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
        alpha_activations += 1;
        generation += 1;
        TEST_ASSERT(alpha->activate_calls == alpha_activations);
        TEST_ASSERT(app_shell_active() == &descriptors[0]);
        TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
        TEST_ASSERT(saved_state_is("alpha", generation) == 0);

        TEST_ASSERT(app_shell_activate("beta") == ESP_OK);
        alpha_deactivations += 1;
        beta_activations += 1;
        generation += 1;
        TEST_ASSERT(alpha->deactivate_calls == alpha_deactivations);
        TEST_ASSERT(beta->activate_calls == beta_activations);
        TEST_ASSERT(app_shell_active() == &descriptors[1]);
        TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
        TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_ACTIVE);
        TEST_ASSERT(saved_state_is("beta", generation) == 0);
        TEST_ASSERT(fake_ui_port_root_create_count()
                    == fake_ui_port_root_destroy_count() + 1);
    }

    TEST_ASSERT(alpha_activations == 120);
    TEST_ASSERT(alpha_deactivations == 120);
    TEST_ASSERT(beta_activations == 60);
    TEST_ASSERT(beta_deactivations == 59);
    TEST_ASSERT(generation == 130);
    TEST_ASSERT(fake_ui_port_root_create_count() == 180);
    TEST_ASSERT(fake_ui_port_root_destroy_count() == 179);
    TEST_ASSERT(saved_state_is("beta", generation) == 0);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_bad_inputs_and_unconfigured", test_bad_inputs_and_unconfigured},
        {"test_activation_switch_and_launcher", test_activation_switch_and_launcher},
        {"test_activation_failure_and_switch_failure",
         test_activation_failure_and_switch_failure},
        {"test_activation_root_lifecycle", test_activation_root_lifecycle},
        {"test_root_create_failure", test_root_create_failure},
        {"test_current_recovery_and_invalid_current",
         test_current_recovery_and_invalid_current},
        {"test_on_config_dispatch", test_on_config_dispatch},
        {"test_configure_while_active_and_repeat_start",
         test_configure_while_active_and_repeat_start},
        {"test_start_failure_retry", test_start_failure_retry},
        {"test_scope_lifecycle_and_post_ui", test_scope_lifecycle_and_post_ui},
        {"test_on_config_scope_pending_and_coalesce",
         test_on_config_scope_pending_and_coalesce},
        {"test_repeated_activation_cycles",
         test_repeated_activation_cycles},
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
    printf("OK: test_app_shell_lifecycle\n");
    return 0;
}
