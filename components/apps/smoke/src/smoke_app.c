#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_sdk.h"
#include "esp_log.h"
#include "lvgl.h"
#include "nomi/ui.h"
#include "smoke_app.h"

#define SMOKE_TAG "nomi.app.smoke"
#define SMOKE_GREETING_MAX 32

static const core_config_setting_t s_settings[] = {
    {
        .id = "greeting",
        .type = CORE_CFG_TYPE_STRING,
        .has_default = true,
        .default_string = "Nomi",
        .max_length = SMOKE_GREETING_MAX,
        .label_zh = "问候语",
        .label_en = "Greeting",
    },
};

typedef struct {
    app_ctx_t *ctx;
    lv_obj_t *greeting_label;
    lv_obj_t *tap_label;
    lv_obj_t *ui_task_label;
    uint32_t tap_count;
} smoke_state_t;

static smoke_state_t s_state;

static esp_err_t read_greeting(const app_ctx_t *ctx, char *out, size_t out_size)
{
    size_t len = out_size;
    esp_err_t error = app_config_get_string(ctx, "greeting", out, &len);
    if (error != ESP_OK) {
        (void)snprintf(out, out_size, "%s", "Nomi");
    }
    return error;
}

static lv_obj_t *create_label(lv_obj_t *parent, const char *text,
                              const lv_font_t *font, uint32_t color,
                              int32_t y_offset)
{
    lv_obj_t *label = lv_label_create(parent);
    if (label == NULL) {
        return NULL;
    }
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y_offset);
    return label;
}

static void smoke_tap_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }
    s_state.tap_count += 1;
    if (s_state.tap_label != NULL) {
        lv_label_set_text_fmt(s_state.tap_label, "Taps: %u",
                              (unsigned)s_state.tap_count);
    }
    ESP_LOGI(SMOKE_TAG, "tap count=%u", (unsigned)s_state.tap_count);
}

static esp_err_t smoke_activate(app_ctx_t *ctx)
{
    lv_obj_t *root = app_ctx_root(ctx);
    if (root == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    memset(&s_state, 0, sizeof s_state);
    s_state.ctx = ctx;

    lv_obj_t *title = create_label(root, "Nomi", &lv_font_montserrat_32,
                                   0xF2F7FA, -130);
    lv_obj_t *subtitle = create_label(root, "App Shell | LVGL 9",
                                      &lv_font_montserrat_14, 0x97A9B8, -85);
    char greeting[SMOKE_GREETING_MAX + 1] = {0};
    esp_err_t error = read_greeting(ctx, greeting, sizeof greeting);
    if (error != ESP_OK) {
        ESP_LOGW(SMOKE_TAG, "greeting read failed: %s",
                 esp_err_to_name(error));
    }
    s_state.greeting_label = create_label(root, greeting,
                                          &lv_font_montserrat_20, 0x5DA9FF,
                                          -35);
    lv_obj_t *button = lv_button_create(root);
    if (title == NULL || subtitle == NULL || s_state.greeting_label == NULL
        || button == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(button, 190, 64);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 45);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x0E2233), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 20, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_add_event_cb(button, smoke_tap_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *button_label = lv_label_create(button);
    if (button_label == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_label_set_text(button_label, "Tap me");
    lv_obj_set_style_text_font(button_label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(button_label, lv_color_hex(0xF2F7FA), 0);
    lv_obj_center(button_label);

    s_state.tap_label = create_label(root, "Taps: 0",
                                     &lv_font_montserrat_16, 0xF2F7FA, 120);
    s_state.ui_task_label = create_label(
        root, core_ui_is_ui_task() ? "UI task: OK" : "UI task: BAD",
        &lv_font_montserrat_14, 0x97A9B8, 155);
    if (s_state.tap_label == NULL || s_state.ui_task_label == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(SMOKE_TAG, "activate root=%p ui_task=%d", (void *)root,
             (int)core_ui_is_ui_task());
    return ESP_OK;
}

static void smoke_deactivate(app_ctx_t *ctx)
{
    (void)ctx;
    ESP_LOGI(SMOKE_TAG, "deactivate");
    memset(&s_state, 0, sizeof s_state);
}

static void smoke_on_config(app_ctx_t *ctx)
{
    char greeting[SMOKE_GREETING_MAX + 1] = {0};
    esp_err_t error = read_greeting(ctx, greeting, sizeof greeting);
    if (error != ESP_OK) {
        ESP_LOGW(SMOKE_TAG, "on_config greeting read failed: %s",
                 esp_err_to_name(error));
        return;
    }
    if (s_state.greeting_label != NULL) {
        lv_label_set_text(s_state.greeting_label, greeting);
    }
    ESP_LOGI(SMOKE_TAG, "on_config greeting=%s", greeting);
}

const app_descriptor_t smoke_app = {
    .sdk_version = APP_SDK_VERSION,
    .id = "smoke",
    .version = "0.1.0",
    .name_zh = "框架自检",
    .name_en = "Smoke",
    .icon = NULL,
    .default_order = 10,
    .default_enabled = true,
    .settings_version = 1,
    .settings = s_settings,
    .settings_count = sizeof(s_settings) / sizeof(s_settings[0]),
    .actions = NULL,
    .actions_count = 0,
    .activate = smoke_activate,
    .deactivate = smoke_deactivate,
    .on_config = smoke_on_config,
};
