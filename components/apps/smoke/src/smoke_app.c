#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_sdk.h"
#include "esp_log.h"
#include "lvgl.h"
#include "nomi/ui.h"
#include "nomi/ui_theme.h"
#include "nomi/ui_widgets.h"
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

static void smoke_tap_cb(void *user_ctx)
{
    (void)user_ctx;
    s_state.tap_count += 1;
    if (s_state.tap_label != NULL) {
        char text[32];
        (void)snprintf(text, sizeof text, "点击: %u",
                       (unsigned)s_state.tap_count);
        nomi_label_set_text(s_state.tap_label, text);
    }
    ESP_LOGI(SMOKE_TAG, "tap count=%u", (unsigned)s_state.tap_count);
}

static lv_obj_t *create_plain_box(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    if (box == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(box);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

static esp_err_t smoke_activate(app_ctx_t *ctx)
{
    lv_obj_t *root = app_ctx_root(ctx);
    if (root == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    memset(&s_state, 0, sizeof s_state);
    s_state.ctx = ctx;

    lv_obj_t *list = nomi_list_create(root);
    if (list == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(list, 380, 380);
    lv_obj_center(list);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *eyebrow =
        nomi_label_create(list, "框架自检 · UI KIT", CORE_UI_FONT_CAPTION,
                          CORE_UI_COLOR_TEXT_MUTED);
    if (eyebrow == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_style_text_letter_space(eyebrow, 1, 0);
    lv_obj_t *title =
        nomi_label_create(list, "诺米", CORE_UI_FONT_H1, CORE_UI_COLOR_TEXT);
    if (title == NULL) {
        return ESP_ERR_NO_MEM;
    }

    lv_obj_t *card = nomi_card_create(list);
    if (card == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(card, 336, 132);
    /* The 1 px border consumes layout space; 19 px padding keeps a 296x92
       content box for the 92 px ring plus a 20 px gap and 184 px text column. */
    lv_obj_set_style_pad_all(card, 19, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(card, 20, 0);

    lv_obj_t *ring = nomi_progress_ring_create(card, 92, 6);
    if (ring == NULL) {
        return ESP_ERR_NO_MEM;
    }
    nomi_progress_ring_set_value(ring, 62);
    lv_obj_t *percent =
        nomi_label_create(ring, "62%", CORE_UI_FONT_LABEL_BOLD,
                          CORE_UI_COLOR_TEXT);
    if (percent == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_center(percent);

    char greeting[SMOKE_GREETING_MAX + 1] = {0};
    esp_err_t error = read_greeting(ctx, greeting, sizeof greeting);
    if (error != ESP_OK) {
        ESP_LOGW(SMOKE_TAG, "greeting read failed: %s",
                 esp_err_to_name(error));
    }

    lv_obj_t *text_col = create_plain_box(card);
    if (text_col == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(text_col, 184, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(text_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(text_col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(text_col, 4, 0);
    lv_obj_t *greeting_caption =
        nomi_label_create(text_col, "问候语", CORE_UI_FONT_CAPTION,
                          CORE_UI_COLOR_TEXT_MUTED);
    s_state.greeting_label =
        nomi_label_create(text_col, greeting, CORE_UI_FONT_TITLE,
                          CORE_UI_COLOR_TEXT);
    if (greeting_caption == NULL || s_state.greeting_label == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_width(s_state.greeting_label, 184);
    lv_label_set_long_mode(s_state.greeting_label, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *actions = create_plain_box(list);
    if (actions == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(actions, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(actions, 16, 0);
    lv_obj_t *button =
        nomi_button_create(actions, "点我", smoke_tap_cb, NULL);
    if (button == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_state.tap_label = nomi_label_create(actions, "点击: 0",
                                          CORE_UI_FONT_CAPTION,
                                          CORE_UI_COLOR_TEXT_SECONDARY);
    if (s_state.tap_label == NULL) {
        return ESP_ERR_NO_MEM;
    }

    lv_obj_t *status = nomi_status_create(list, NOMI_STATUS_READY);
    if (status == NULL) {
        return ESP_ERR_NO_MEM;
    }
    nomi_status_set_text(status, "组件就绪");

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
        nomi_label_set_text(s_state.greeting_label, greeting);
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
