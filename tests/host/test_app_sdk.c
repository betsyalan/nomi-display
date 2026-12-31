#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_sdk.h"
#include "config_fixtures.h"
#include "fake_nvs_backend.h"
#include "fake_weather_port.h"
#include "fake_ui_port.h"
#include "fake_storage_backend.h"
#include "nomi/app_ctx_internal.h"
#include "nomi/config_internal.h"
#include "nomi/storage_internal.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"
#include "nomi/weather_internal.h"
#include "test_support.h"

static fake_nvs_backend_t nvs;
static fake_storage_backend_t fake;
static uint8_t storage_work_buf[CORE_STORAGE_APP_FILE_MAX];
static core_config_setting_t app_settings[5];

static bool only_today_registered(const char *app_id, void *ctx)
{
    (void)ctx;
    return app_id != NULL && strcmp(app_id, "today") == 0;
}

static int setup_runtime(void)
{
    fake_nvs_init(&nvs);
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, 3u * 1024u * 1024u);
    app_settings[0] = fixture_bool_setting();
    app_settings[1] = fixture_int_setting();
    app_settings[2] = fixture_number_setting();
    app_settings[3] = fixture_string_setting();
    app_settings[4] = fixture_enum_setting();
    core_storage_config_t storage = {
        .backend = &fake.backend,
        .work_buf = storage_work_buf,
        .work_buf_size = sizeof storage_work_buf,
        .app_registered = only_today_registered,
    };
    if (core_storage_configure(&storage) != ESP_OK) {
        return 1;
    }
    core_config_config_t config = {.nvs = &nvs.backend};
    if (core_config_configure(&config) != ESP_OK) {
        return 1;
    }
    return core_config_register_app("today", 2, app_settings, 5) == ESP_OK ? 0 : 1;
}

typedef struct {
    int calls;
    int value;
} ui_callback_arg_t;

static void ui_callback(void *arg)
{
    ui_callback_arg_t *entry = arg;
    entry->calls += 1;
}

static int test_app_post_ui(void)
{
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    TEST_ASSERT(setup_runtime() == 0);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    app_ctx_t ctx = {.app_id = "today", .scope = scope};
    ui_callback_arg_t arg = {.calls = 0, .value = 7};
    TEST_ASSERT(app_post_ui(&ctx, ui_callback, &arg) == ESP_OK);
    TEST_ASSERT(arg.calls == 0);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(arg.calls == 1);
    TEST_ASSERT(app_post_ui(NULL, ui_callback, &arg) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_post_ui(&ctx, NULL, &arg) == ESP_ERR_NOMI_VALIDATION);
    app_ctx_t no_scope = {.app_id = "today", .scope = NULL};
    TEST_ASSERT(app_post_ui(&no_scope, ui_callback, &arg) == ESP_ERR_NOMI_VALIDATION);
    core_ui_scope_destroy(scope);
    TEST_ASSERT(app_post_ui(&ctx, ui_callback, &arg) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_ui_scope_process(ctx.scope) == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static app_ctx_t *g_sdk_ctx;
static int g_sdk_log[8];
static size_t g_sdk_log_count;

static void sdk_log_callback(void *arg)
{
    int value = *(int *)arg;
    if (g_sdk_log_count < sizeof(g_sdk_log) / sizeof(g_sdk_log[0])) {
        g_sdk_log[g_sdk_log_count] = value;
    }
    g_sdk_log_count += 1;
}

static void sdk_reentrant_callback(void *arg)
{
    int value = *(int *)arg;
    if (g_sdk_log_count < sizeof(g_sdk_log) / sizeof(g_sdk_log[0])) {
        g_sdk_log[g_sdk_log_count] = value;
    }
    g_sdk_log_count += 1;
    if (value == 1) {
        static int nested = 3;
        (void)app_post_ui(g_sdk_ctx, sdk_reentrant_callback, &nested);
    }
}

static int test_app_post_ui_fifo_and_reentrant(void)
{
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    app_ctx_t ctx = {.app_id = "today", .scope = scope};
    g_sdk_ctx = &ctx;
    static int first = 1;
    static int second = 2;
    g_sdk_log_count = 0;
    TEST_ASSERT(app_post_ui(&ctx, sdk_reentrant_callback, &first) == ESP_OK);
    TEST_ASSERT(app_post_ui(&ctx, sdk_reentrant_callback, &second) == ESP_OK);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_sdk_log_count == 3);
    TEST_ASSERT(g_sdk_log[0] == 1 && g_sdk_log[1] == 2 && g_sdk_log[2] == 3);
    g_sdk_log_count = 0;
    TEST_ASSERT(app_post_ui(&ctx, sdk_log_callback, &first) == ESP_OK);
    TEST_ASSERT(app_post_ui(&ctx, sdk_log_callback, &second) == ESP_OK);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_sdk_log_count == 2);
    TEST_ASSERT(g_sdk_log[0] == 1 && g_sdk_log[1] == 2);
    core_ui_scope_destroy(scope);
    g_sdk_ctx = NULL;
    return 0;
}

static int test_ctx_app_id(void)
{
    app_ctx_t ctx = {.app_id = "today", .scope = NULL};
    TEST_ASSERT(strcmp(app_ctx_app_id(&ctx), "today") == 0);
    TEST_ASSERT(app_ctx_app_id(NULL) == NULL);
    return 0;
}

static int test_ctx_root(void)
{
    static int root_storage;
    lv_obj_t *root = (lv_obj_t *)&root_storage;
    app_ctx_t ctx = {.app_id = "today", .scope = NULL, .root = root};
    TEST_ASSERT(app_ctx_root(&ctx) == root);
    TEST_ASSERT(app_ctx_root(NULL) == NULL);
    app_ctx_t no_root = {.app_id = "today", .scope = NULL, .root = NULL};
    TEST_ASSERT(app_ctx_root(&no_root) == NULL);
    return 0;
}

static int test_config_wrappers(void)
{
    TEST_ASSERT(setup_runtime() == 0);
    app_ctx_t ctx = {.app_id = "today", .scope = NULL};
    bool b = false;
    int32_t i = 0;
    double n = 0.0;
    char text[64];
    size_t len = sizeof text;
    TEST_ASSERT(app_config_get_bool(&ctx, "weather_enabled", &b) == ESP_OK && b);
    TEST_ASSERT(app_config_get_int(&ctx, "weather_refresh_minutes", &i) == ESP_OK
                && i == 30);
    TEST_ASSERT(app_config_get_number(&ctx, "weather_latitude", &n) == ESP_OK
                && n == 22.5);
    len = sizeof text;
    TEST_ASSERT(app_config_get_string(&ctx, "weather_location_name", text, &len)
                == ESP_OK);
    TEST_ASSERT(strcmp(text, "上海") == 0);
    len = sizeof text;
    TEST_ASSERT(app_config_get_enum(&ctx, "language", text, &len) == ESP_OK);
    TEST_ASSERT(strcmp(text, "zh-CN") == 0);

    core_config_value_t patch[] = {
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
        {.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = 31.2},
        {.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "北京"},
        {.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "en-US"},
    };
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, patch, 5, &result) == ESP_OK);
    TEST_ASSERT(app_config_get_bool(&ctx, "weather_enabled", &b) == ESP_OK && !b);
    TEST_ASSERT(app_config_get_int(&ctx, "weather_refresh_minutes", &i) == ESP_OK
                && i == 60);
    TEST_ASSERT(app_config_get_number(&ctx, "weather_latitude", &n) == ESP_OK
                && n == 31.2);
    len = sizeof text;
    TEST_ASSERT(app_config_get_string(&ctx, "weather_location_name", text, &len)
                == ESP_OK);
    TEST_ASSERT(strcmp(text, "北京") == 0);
    len = sizeof text;
    TEST_ASSERT(app_config_get_enum(&ctx, "language", text, &len) == ESP_OK);
    TEST_ASSERT(strcmp(text, "en-US") == 0);

    char tiny[2];
    size_t required = sizeof tiny;
    TEST_ASSERT(app_config_get_enum(&ctx, "language", tiny, &required)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(required == 6);

    TEST_ASSERT(app_config_get_bool(NULL, "weather_enabled", &b)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_bool(&ctx, NULL, &b) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_bool(&ctx, "weather_enabled", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_int(&ctx, "weather_refresh_minutes", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_number(&ctx, "weather_latitude", NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_string(&ctx, "weather_location_name", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_string(&ctx, "weather_location_name", text, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_enum(NULL, "language", text, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_enum(&ctx, "language", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_config_get_enum(&ctx, "language", text, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_storage_wrappers(void)
{
    TEST_ASSERT(setup_runtime() == 0);
    app_ctx_t ctx = {.app_id = "today", .scope = NULL};
    static const uint8_t state_data[] = "sdk-state";
    static const uint8_t cache_data[] = "sdk-cache";
    uint8_t buffer[32];
    size_t len = sizeof buffer;
    TEST_ASSERT(app_storage_write(&ctx, CORE_STORAGE_AREA_STATE, "state.bin",
                                  state_data, sizeof state_data - 1) == ESP_OK);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/today/state/state.bin") != NULL);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/other/state/state.bin") == NULL);
    len = sizeof buffer;
    TEST_ASSERT(app_storage_read(&ctx, CORE_STORAGE_AREA_STATE, "state.bin",
                                 buffer, &len) == ESP_OK);
    TEST_ASSERT(len == sizeof state_data - 1);
    TEST_ASSERT(memcmp(buffer, state_data, len) == 0);
    TEST_ASSERT(app_storage_write(&ctx, CORE_STORAGE_AREA_CACHE, "cache.bin",
                                  cache_data, sizeof cache_data - 1) == ESP_OK);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/today/cache/cache.bin") != NULL);
    len = sizeof buffer;
    TEST_ASSERT(app_storage_read(&ctx, CORE_STORAGE_AREA_CACHE, "cache.bin",
                                 buffer, &len) == ESP_OK);
    TEST_ASSERT(len == sizeof cache_data - 1);
    TEST_ASSERT(memcmp(buffer, cache_data, len) == 0);
    TEST_ASSERT(app_storage_delete(&ctx, CORE_STORAGE_AREA_STATE, "state.bin")
                == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/state.bin"));
    len = sizeof buffer;
    TEST_ASSERT(app_storage_read(&ctx, CORE_STORAGE_AREA_STATE, "state.bin",
                                 buffer, &len) == ESP_ERR_NOMI_NOT_FOUND);

    app_ctx_t other = {.app_id = "other", .scope = NULL};
    TEST_ASSERT(app_storage_write(&other, CORE_STORAGE_AREA_STATE, "state.bin",
                                  state_data, sizeof state_data - 1)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(app_storage_write(&ctx, CORE_STORAGE_AREA_STATE, "../escape.bin",
                                  state_data, sizeof state_data - 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_storage_write(NULL, CORE_STORAGE_AREA_STATE, "state.bin",
                                  state_data, sizeof state_data - 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_storage_read(NULL, CORE_STORAGE_AREA_STATE, "state.bin",
                                 buffer, &len) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_storage_delete(NULL, CORE_STORAGE_AREA_STATE, "state.bin")
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int g_app_weather_calls;

static void app_weather_callback(const core_weather_snapshot_t *snapshot,
                                 void *user_ctx)
{
    (void)snapshot;
    (void)user_ctx;
    g_app_weather_calls += 1;
}

static int test_weather_wrappers(void)
{
    core_weather_service_shutdown();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    TEST_ASSERT(setup_runtime() == 0);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    app_ctx_t ctx = {.app_id = "today", .scope = scope};
    fake_weather_port_t weather_fake;
    fake_weather_port_init(&weather_fake);
    TEST_ASSERT(core_weather_service_init(&weather_fake.port) == ESP_OK);
    core_weather_settings_t settings = {0};
    settings.enabled = true;
    settings.provider = WEATHER_PROVIDER_AUTO;
    settings.has_location = true;
    settings.latitude = 31.2304;
    settings.longitude = 121.4737;
    settings.refresh_minutes = 30;
    (void)snprintf(settings.location_name, sizeof settings.location_name, "%s",
                   "测试市");
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_sub_t sub = {0};
    g_app_weather_calls = 0;
    TEST_ASSERT(app_weather_subscribe(NULL, app_weather_callback, NULL, &sub)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_weather_subscribe(&ctx, NULL, NULL, &sub)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(app_weather_subscribe(&ctx, app_weather_callback, NULL, &sub)
                == ESP_OK);
    TEST_ASSERT(fake_weather_scope_process(&weather_fake));
    TEST_ASSERT(g_app_weather_calls == 1);
    weather_fake.ui_task = false;
    TEST_ASSERT(app_weather_unsubscribe(&sub) == ESP_ERR_NOMI_NOT_READY);
    weather_fake.ui_task = true;
    TEST_ASSERT(app_weather_unsubscribe(&sub) == ESP_OK);
    TEST_ASSERT(app_weather_unsubscribe(NULL) == ESP_ERR_NOMI_VALIDATION);
    core_weather_service_shutdown();
    core_ui_scope_destroy(scope);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_ctx_app_id", test_ctx_app_id},
        {"test_ctx_root", test_ctx_root},
        {"test_app_post_ui", test_app_post_ui},
        {"test_app_post_ui_fifo_and_reentrant",
         test_app_post_ui_fifo_and_reentrant},
        {"test_config_wrappers", test_config_wrappers},
        {"test_storage_wrappers", test_storage_wrappers},
        {"test_weather_wrappers", test_weather_wrappers},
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
    printf("OK: test_app_sdk\n");
    return 0;
}
