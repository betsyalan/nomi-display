#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "app_sdk.h"
#include "esp_log.h"
#include "lvgl.h"
#include "today_app.h"
#include "today_model.h"
#include "today_settings.h"
#include "today_view.h"

#define TODAY_TAG "nomi.app.today"
#define TODAY_TIMER_PERIOD_MS 1000u

typedef struct {
    today_view_t *view;
    lv_timer_t *timer;
    core_weather_sub_t weather_sub;
    bool weather_subscribed;
    bool active;
    uint32_t core_generation;
    today_settings_t settings;
    today_language_t language;
    today_units_t units;
    bool weather_enabled;
    core_weather_snapshot_t weather;
    bool weather_error_logged;
} today_state_t;

static today_state_t s_state;

static void today_deactivate(app_ctx_t *ctx);

static const char *today_style_name(today_clock_style_t style)
{
    switch (style) {
    case TODAY_CLOCK_MINIMAL:
        return "minimal";
    case TODAY_CLOCK_SUNSET:
        return "sunset";
    case TODAY_CLOCK_MINT:
        return "mint";
    case TODAY_CLOCK_CLASSIC:
    default:
        return "classic";
    }
}

static void today_read_settings(const app_ctx_t *ctx,
                                today_settings_t *settings)
{
    char style[16] = {0};
    size_t length = sizeof style;
    if (app_config_get_enum(ctx, "clock_style", style, &length) == ESP_OK) {
        settings->clock_style = today_clock_style_from_string(style);
    }
    bool value = settings->show_seconds;
    if (app_config_get_bool(ctx, "show_seconds", &value) == ESP_OK) {
        settings->show_seconds = value;
    }
    value = settings->show_lunar;
    if (app_config_get_bool(ctx, "show_lunar", &value) == ESP_OK) {
        settings->show_lunar = value;
    }
}

static bool today_read_core_enum(const char *key, char *out, size_t capacity)
{
    size_t length = capacity;
    out[0] = '\0';
    return core_config_get_core_enum(key, out, &length) == ESP_OK;
}

static void today_read_core_config(today_state_t *state, bool read_generation)
{
    char text[16];
    if (today_read_core_enum("language", text, sizeof text)) {
        state->language = today_language_from_string(text);
    }
    bool enabled = state->weather_enabled;
    if (core_config_get_core_bool("weather_enabled", &enabled) == ESP_OK) {
        state->weather_enabled = enabled;
    }
    if (today_read_core_enum("weather_units", text, sizeof text)) {
        state->units = today_units_from_string(text);
    }
    if (read_generation) {
        uint32_t generation = 0;
        if (core_config_get_core_generation(&generation) == ESP_OK) {
            state->core_generation = generation;
        }
    }
}

static void today_check_core_config(void)
{
    uint32_t generation = 0;
    if (core_config_get_core_generation(&generation) != ESP_OK) {
        return;
    }
    if (generation == s_state.core_generation) {
        return;
    }
    s_state.core_generation = generation;
    today_read_core_config(&s_state, false);
}

static void today_read_weather(today_state_t *state)
{
    core_weather_snapshot_t snapshot;
    memset(&snapshot, 0, sizeof snapshot);
    esp_err_t error = core_weather_get_snapshot(&snapshot);
    if (error == ESP_OK) {
        state->weather = snapshot;
        state->weather_error_logged = false;
        return;
    }
    if (!state->weather_error_logged) {
        ESP_LOGW(TODAY_TAG, "weather snapshot read failed: %s",
                 esp_err_to_name(error));
        state->weather_error_logged = true;
    }
    memset(&state->weather, 0, sizeof state->weather);
}

static void today_refresh(void)
{
    if (s_state.view == NULL) {
        return;
    }
    today_inputs_t inputs;
    memset(&inputs, 0, sizeof inputs);
    core_time_local_t local;
    memset(&local, 0, sizeof local);
    esp_err_t time_error = core_time_get_local(&local);
    if (time_error == ESP_OK && local.valid) {
        inputs.time_valid = true;
        inputs.local = local;
        inputs.now_epoch = (int64_t)time(NULL);
    } else {
        inputs.time_valid = false;
        inputs.local = local;
        inputs.now_epoch = 0;
    }
    if (inputs.time_valid) {
        core_lunar_t lunar;
        memset(&lunar, 0, sizeof lunar);
        if (core_time_get_lunar(&local, &lunar) == ESP_OK) {
            inputs.lunar_valid = true;
            inputs.lunar = lunar;
        }
    }
    inputs.weather_enabled = s_state.weather_enabled;
    inputs.weather = s_state.weather;
    inputs.language = s_state.language;
    inputs.units = s_state.units;
    inputs.settings = s_state.settings;

    today_view_model_t model;
    esp_err_t error = today_model_compute(&inputs, &model);
    if (error != ESP_OK) {
        ESP_LOGW(TODAY_TAG, "model compute failed: %s",
                 esp_err_to_name(error));
        return;
    }
    today_view_set_language(s_state.view, s_state.language);
    today_view_apply(s_state.view, &model);
}

static void today_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (!s_state.active || s_state.view == NULL) {
        return;
    }
    today_check_core_config();
    today_read_weather(&s_state);
    today_refresh();
}

static void today_weather_cb(const core_weather_snapshot_t *snapshot,
                             void *user_ctx)
{
    (void)user_ctx;
    if (!s_state.active || s_state.view == NULL || snapshot == NULL) {
        return;
    }
    s_state.weather = *snapshot;
    today_check_core_config();
    today_refresh();
}

static esp_err_t today_activate(app_ctx_t *ctx)
{
    if (ctx == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    lv_obj_t *root = app_ctx_root(ctx);
    if (root == NULL) {
        ESP_LOGE(TODAY_TAG, "activate root is NULL");
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (s_state.active || s_state.view != NULL || s_state.timer != NULL) {
        today_deactivate(ctx);
    }
    memset(&s_state, 0, sizeof s_state);
    s_state.settings.clock_style = TODAY_CLOCK_CLASSIC;
    s_state.settings.show_seconds = true;
    s_state.settings.show_lunar = true;
    s_state.language = TODAY_LANG_ZH_CN;
    s_state.units = TODAY_UNITS_METRIC;
    s_state.weather_enabled = true;

    today_read_settings(ctx, &s_state.settings);
    today_read_core_config(&s_state, true);
    today_read_weather(&s_state);

    s_state.view = today_view_create(root);
    if (s_state.view == NULL) {
        ESP_LOGE(TODAY_TAG, "view create failed");
        memset(&s_state, 0, sizeof s_state);
        return ESP_ERR_NO_MEM;
    }
    today_view_set_language(s_state.view, s_state.language);

    s_state.timer = lv_timer_create(today_timer_cb, TODAY_TIMER_PERIOD_MS,
                                    NULL);
    if (s_state.timer == NULL) {
        ESP_LOGE(TODAY_TAG, "timer create failed");
        today_view_destroy(s_state.view);
        memset(&s_state, 0, sizeof s_state);
        return ESP_ERR_NO_MEM;
    }
    s_state.active = true;
    esp_err_t error = app_weather_subscribe(ctx, today_weather_cb, NULL,
                                            &s_state.weather_sub);
    if (error == ESP_OK) {
        s_state.weather_subscribed = true;
    } else {
        ESP_LOGW(TODAY_TAG, "weather subscribe failed: %s",
                 esp_err_to_name(error));
    }
    today_refresh();
    ESP_LOGI(TODAY_TAG, "activate root=%p ui_task=%d objects=%u", (void *)root,
             (int)core_ui_is_ui_task(),
             today_view_object_count(s_state.view));
    return ESP_OK;
}

static void today_deactivate(app_ctx_t *ctx)
{
    (void)ctx;
    if (s_state.timer != NULL) {
        lv_timer_delete(s_state.timer);
        s_state.timer = NULL;
    }
    if (s_state.weather_subscribed) {
        esp_err_t error = app_weather_unsubscribe(&s_state.weather_sub);
        if (error != ESP_OK) {
            ESP_LOGW(TODAY_TAG, "weather unsubscribe failed: %s",
                     esp_err_to_name(error));
        }
        s_state.weather_subscribed = false;
    }
    if (s_state.view != NULL) {
        today_view_destroy(s_state.view);
        s_state.view = NULL;
    }
    memset(&s_state, 0, sizeof s_state);
    ESP_LOGI(TODAY_TAG, "deactivate");
}

static void today_on_config(app_ctx_t *ctx)
{
    if (ctx == NULL || !s_state.active || s_state.view == NULL) {
        return;
    }
    today_read_settings(ctx, &s_state.settings);
    today_check_core_config();
    today_read_weather(&s_state);
    today_refresh();
    ESP_LOGI(TODAY_TAG, "config style=%s show_seconds=%d show_lunar=%d",
             today_style_name(s_state.settings.clock_style),
             (int)s_state.settings.show_seconds,
             (int)s_state.settings.show_lunar);
}

const app_descriptor_t today_app = {
    .sdk_version = APP_SDK_VERSION,
    .id = "today",
    .version = "1.0.0",
    .name_zh = "Today",
    .name_en = "Today",
    .icon = NULL,
    .default_order = 10,
    .default_enabled = true,
    .settings_version = 1,
    .settings = today_settings_items,
    .settings_count = TODAY_SETTINGS_COUNT,
    .actions = NULL,
    .actions_count = 0,
    .activate = today_activate,
    .deactivate = today_deactivate,
    .on_config = today_on_config,
};
