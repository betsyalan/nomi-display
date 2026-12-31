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
static app_descriptor_t descriptors[4];

typedef struct {
    const char *id;
    int activate_calls;
    int deactivate_calls;
    int last_deactivate_state;
    int on_config_calls;
    esp_err_t activate_result;
    app_ctx_t *ctx;
    core_ui_scope_t *scope;
    lv_obj_t *root;
} test_app_t;

static test_app_t test_apps[4];

static test_app_t *state_for_id(const char *id)
{
    for (size_t i = 0; i < 4; ++i) {
        if (test_apps[i].id != NULL && id != NULL && strcmp(test_apps[i].id, id) == 0) {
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
    app->ctx = ctx;
    app->scope = ctx->scope;
    app->root = app_ctx_root(ctx);
    return app->activate_result;
}

static void test_on_config(app_ctx_t *ctx)
{
    test_app_t *app = state_for_id(app_ctx_app_id(ctx));
    if (app != NULL) {
        app->on_config_calls += 1;
    }
}

static void test_deactivate(app_ctx_t *ctx)
{
    const char *id = app_ctx_app_id(ctx);
    test_app_t *app = state_for_id(id);
    if (app == NULL) {
        return;
    }
    app->last_deactivate_state = (int)app_shell_app_state(id);
    app->deactivate_calls += 1;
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
    static const char *ids[4] = {"alpha", "beta", "gamma", "delta"};
    static const int orders[4] = {30, 10, 20, 10};
    app_settings[0] = fixture_bool_setting();
    app_settings[1] = fixture_int_setting();
    for (size_t i = 0; i < 4; ++i) {
        memset(&descriptors[i], 0, sizeof descriptors[i]);
        descriptors[i].sdk_version = APP_SDK_VERSION;
        descriptors[i].id = ids[i];
        descriptors[i].version = "1.0.0";
        descriptors[i].name_zh = "测试";
        descriptors[i].name_en = "Test";
        descriptors[i].default_order = orders[i];
        descriptors[i].default_enabled = true;
        descriptors[i].settings_version = 1;
        descriptors[i].settings = app_settings;
        descriptors[i].settings_count = 2;
        descriptors[i].activate = test_activate;
        descriptors[i].deactivate = test_deactivate;
        descriptors[i].on_config = test_on_config;
    }
}

static void reset_test_apps(void)
{
    memset(test_apps, 0, sizeof test_apps);
    for (size_t i = 0; i < 4; ++i) {
        test_apps[i].id = descriptors[i].id;
        test_apps[i].activate_result = ESP_OK;
    }
}

static int fresh_runtime(void)
{
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    (void)app_shell_show_launcher();
    fake_nvs_init(&nvs);
    fake_storage_init(&fake);
    setup_descriptors();
    reset_test_apps();
    return configure_backends();
}

static int shell_start_all(void)
{
    const app_descriptor_t *list[] = {&descriptors[0], &descriptors[1],
                                      &descriptors[2], &descriptors[3]};
    app_shell_config_t config = {.descriptors = list, .descriptor_count = 4};
    if (app_shell_configure(&config) != ESP_OK) {
        return 1;
    }
    return app_shell_start() == ESP_OK ? 0 : 1;
}

static int read_saved(core_config_apps_state_t *state)
{
    return core_config_apps_state_load(state) == ESP_OK ? 0 : 1;
}

static bool visible_id_is(size_t index, const char *id)
{
    const app_descriptor_t *descriptor = app_shell_visible_get(index);
    return descriptor != NULL && strcmp(descriptor->id, id) == 0;
}

static int test_effective_order_visible_and_validation(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_visible_count() == 4);
    TEST_ASSERT(visible_id_is(0, "beta"));
    TEST_ASSERT(visible_id_is(1, "delta"));
    TEST_ASSERT(visible_id_is(2, "gamma"));
    TEST_ASSERT(visible_id_is(3, "alpha"));
    TEST_ASSERT(app_shell_visible_get(4) == NULL);
    TEST_ASSERT(app_shell_is_enabled("beta"));

    TEST_ASSERT(app_shell_set_enabled("beta", false) == ESP_OK);
    TEST_ASSERT(!app_shell_is_enabled("beta"));
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(visible_id_is(0, "delta"));
    TEST_ASSERT(visible_id_is(1, "gamma"));
    TEST_ASSERT(visible_id_is(2, "alpha"));
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 1);
    TEST_ASSERT(saved.enabled_count == 1);
    TEST_ASSERT(strcmp(saved.enabled[0].app_id, "beta") == 0);
    TEST_ASSERT(!saved.enabled[0].enabled);
    core_config_apps_state_free(&saved);

    const char *order1[] = {"gamma", "alpha"};
    TEST_ASSERT(app_shell_set_order(order1, 2) == ESP_OK);
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(visible_id_is(0, "gamma"));
    TEST_ASSERT(visible_id_is(1, "alpha"));
    TEST_ASSERT(visible_id_is(2, "delta"));
    const char *order2[] = {"gamma", "alpha", "ghost"};
    TEST_ASSERT(app_shell_set_order(order2, 3) == ESP_OK);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 2);
    TEST_ASSERT(saved.order_count == 2);
    TEST_ASSERT(strcmp(saved.order[0], "gamma") == 0);
    TEST_ASSERT(strcmp(saved.order[1], "alpha") == 0);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_set_order(order2, 3) == ESP_OK);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 2);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    uint32_t generation_before = 0;
    TEST_ASSERT(read_saved(&saved) == 0);
    generation_before = saved.generation;
    core_config_apps_state_free(&saved);
    test_app_t *alpha = state_for_id("alpha");
    int alpha_activations = alpha->activate_calls;
    const char *order3[] = {"alpha", "gamma"};
    TEST_ASSERT(app_shell_set_order(order3, 2) == ESP_OK);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(alpha->activate_calls == alpha_activations);
    TEST_ASSERT(alpha->deactivate_calls == 0);
    TEST_ASSERT(alpha->ctx != NULL && alpha->ctx->scope == alpha->scope);
    TEST_ASSERT(alpha->scope != NULL);
    TEST_ASSERT(alpha->root != NULL && alpha->ctx->root == alpha->root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    TEST_ASSERT(alpha->on_config_calls == 0);
    TEST_ASSERT(visible_id_is(0, "alpha"));
    TEST_ASSERT(visible_id_is(1, "gamma"));
    TEST_ASSERT(visible_id_is(2, "delta"));
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == generation_before + 1);
    uint32_t generation_after = saved.generation;
    core_config_apps_state_free(&saved);

    const char *duplicate[] = {"alpha", "alpha"};
    const char *invalid[] = {"Bad"};
    TEST_ASSERT(app_shell_set_order(duplicate, 2) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_set_order(invalid, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_set_order(NULL, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_set_enabled(NULL, true) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_shell_set_enabled("ghost", true) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == generation_after);
    TEST_ASSERT(saved.order_count == 2);
    TEST_ASSERT(strcmp(saved.order[0], "alpha") == 0);
    core_config_apps_state_free(&saved);
    return 0;
}

static int test_disable_current_and_reenable(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_set_enabled("alpha", false) == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->last_deactivate_state == APP_STATE_DEACTIVATING);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_DISABLED);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 2);
    TEST_ASSERT(saved.enabled_count == 1 && !saved.enabled[0].enabled);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(!visible_id_is(0, "alpha") && !visible_id_is(1, "alpha")
                && !visible_id_is(2, "alpha"));

    TEST_ASSERT(app_shell_set_enabled("alpha", true) == ESP_OK);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_active() == NULL);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_LAUNCHER);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 3);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);

    TEST_ASSERT(app_shell_show_launcher() == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 2);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    TEST_ASSERT(saved.generation == 4);
    core_config_apps_state_free(&saved);
    TEST_ASSERT(app_shell_set_enabled("alpha", false) == ESP_OK);
    TEST_ASSERT(alpha->deactivate_calls == 2);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_DISABLED);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.current == NULL);
    TEST_ASSERT(saved.generation == 5);
    core_config_apps_state_free(&saved);
    return 0;
}

static int test_persistence_failure_rollback(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    test_app_t *alpha = state_for_id("alpha");
    test_app_t *beta = state_for_id("beta");
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(app_shell_set_enabled("alpha", false) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(alpha->deactivate_calls == 1);
    TEST_ASSERT(alpha->activate_calls == 2);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    TEST_ASSERT(app_shell_foreground() == APP_SHELL_FOREGROUND_APP);
    TEST_ASSERT(app_shell_is_enabled("alpha"));
    TEST_ASSERT(visible_id_is(3, "alpha"));
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    TEST_ASSERT(saved.generation == 1);
    TEST_ASSERT(saved.enabled_count == 0);
    core_config_apps_state_free(&saved);

    const char *order[] = {"alpha", "gamma"};
    TEST_ASSERT(app_shell_set_order(order, 2) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(visible_id_is(0, "beta"));
    TEST_ASSERT(visible_id_is(1, "delta"));
    TEST_ASSERT(visible_id_is(2, "gamma"));
    TEST_ASSERT(visible_id_is(3, "alpha"));
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 1 && saved.order_count == 0);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(app_shell_set_enabled("beta", false) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_INACTIVE);
    TEST_ASSERT(app_shell_is_enabled("beta"));
    TEST_ASSERT(visible_id_is(0, "beta"));
    TEST_ASSERT(beta->deactivate_calls == 0);
    nvs.fail_set = ESP_OK;
    return 0;
}

static int test_restart_restores_state_and_prunes_unknown(void)
{
    TEST_ASSERT(fresh_runtime() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_set_enabled("beta", false) == ESP_OK);
    const char *order[] = {"gamma", "beta"};
    TEST_ASSERT(app_shell_set_order(order, 2) == ESP_OK);
    TEST_ASSERT(app_shell_activate("alpha") == ESP_OK);
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(visible_id_is(0, "gamma"));
    TEST_ASSERT(visible_id_is(1, "delta"));
    TEST_ASSERT(visible_id_is(2, "alpha"));

    TEST_ASSERT(configure_backends() == 0);
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_DISABLED);
    TEST_ASSERT(app_shell_app_state("alpha") == APP_STATE_ACTIVE);
    TEST_ASSERT(app_shell_active() == &descriptors[0]);
    test_app_t *alpha = state_for_id("alpha");
    TEST_ASSERT(alpha->ctx != NULL && alpha->scope != NULL);
    TEST_ASSERT(alpha->ctx->scope == alpha->scope);
    TEST_ASSERT(alpha->root != NULL && alpha->ctx->root == alpha->root);
    TEST_ASSERT(app_ctx_root(alpha->ctx) == alpha->root);
    TEST_ASSERT(alpha->on_config_calls == 0);
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(visible_id_is(0, "gamma"));
    TEST_ASSERT(visible_id_is(1, "delta"));
    TEST_ASSERT(visible_id_is(2, "alpha"));
    core_config_apps_state_t saved;
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 3);
    TEST_ASSERT(saved.current != NULL && strcmp(saved.current, "alpha") == 0);
    core_config_apps_state_free(&saved);

    TEST_ASSERT(fresh_runtime() == 0);
    const char *seed = "{\"format\":\"nomi.apps-state\",\"format_version\":1,"
                       "\"generation\":2,\"current\":\"alpha\","
                       "\"enabled\":{\"beta\":false,\"ghost\":true},"
                       "\"order\":[\"ghost\",\"gamma\"]}";
    TEST_ASSERT(fake_nvs_seed(&nvs, "nomi_cfg", "apps", seed, strlen(seed)));
    TEST_ASSERT(shell_start_all() == 0);
    TEST_ASSERT(app_shell_app_state("beta") == APP_STATE_DISABLED);
    TEST_ASSERT(app_shell_visible_count() == 3);
    TEST_ASSERT(visible_id_is(0, "gamma"));
    TEST_ASSERT(visible_id_is(1, "delta"));
    TEST_ASSERT(visible_id_is(2, "alpha"));
    TEST_ASSERT(app_shell_set_enabled("delta", false) == ESP_OK);
    TEST_ASSERT(read_saved(&saved) == 0);
    TEST_ASSERT(saved.generation == 3);
    TEST_ASSERT(saved.enabled_count == 2);
    TEST_ASSERT(saved.order_count == 1);
    TEST_ASSERT(strcmp(saved.order[0], "gamma") == 0);
    for (size_t i = 0; i < saved.enabled_count; ++i) {
        TEST_ASSERT(strcmp(saved.enabled[i].app_id, "ghost") != 0);
    }
    core_config_apps_state_free(&saved);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_effective_order_visible_and_validation",
         test_effective_order_visible_and_validation},
        {"test_disable_current_and_reenable", test_disable_current_and_reenable},
        {"test_persistence_failure_rollback", test_persistence_failure_rollback},
        {"test_restart_restores_state_and_prunes_unknown",
         test_restart_restores_state_and_prunes_unknown},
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
    printf("OK: test_app_shell_state\n");
    return 0;
}
