#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "nomi/ui_widgets.h"

typedef struct {
    nomi_button_cb_t cb;
    void *user_ctx;
} nomi_button_ctx_t;

static const lv_font_t *theme_font(core_ui_font_role_t role)
{
    const lv_font_t *font = core_ui_font(role);
    if (font == NULL) {
        font = core_ui_font(CORE_UI_FONT_BODY);
    }
    return font;
}

static void button_event_cb(lv_event_t *event)
{
    nomi_button_ctx_t *ctx = lv_event_get_user_data(event);
    if (ctx != NULL && ctx->cb != NULL) {
        ctx->cb(ctx->user_ctx);
    }
}

static void button_delete_cb(lv_event_t *event)
{
    free(lv_event_get_user_data(event));
}

lv_obj_t *nomi_label_create(lv_obj_t *parent, const char *text,
                            core_ui_font_role_t font,
                            core_ui_color_role_t color)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL || text == NULL) {
        return NULL;
    }
    lv_obj_t *label = lv_label_create(parent);
    if (label == NULL) {
        return NULL;
    }
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, theme_font(font), 0);
    lv_obj_set_style_text_color(label, core_ui_color(color), 0);
    return label;
}

void nomi_label_set_text(lv_obj_t *label, const char *text)
{
    assert(core_ui_is_ui_task());
    if (label != NULL && text != NULL) {
        lv_label_set_text(label, text);
    }
}

lv_obj_t *nomi_button_create(lv_obj_t *parent, const char *text,
                             nomi_button_cb_t cb, void *user_ctx)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *button = lv_button_create(parent);
    if (button == NULL) {
        return NULL;
    }
    lv_obj_set_size(button, 160, 52);
    lv_obj_set_style_bg_color(button, core_ui_color(CORE_UI_COLOR_ACCENT), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 26, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_pad_all(button, 12, 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICK_FOCUSABLE);

    lv_obj_t *label = lv_label_create(button);
    if (label == NULL) {
        lv_obj_delete(button);
        return NULL;
    }
    lv_label_set_text(label, text != NULL ? text : "");
    lv_obj_set_style_text_font(label, theme_font(CORE_UI_FONT_LABEL_BOLD), 0);
    lv_obj_set_style_text_color(label, core_ui_color(CORE_UI_COLOR_BG), 0);
    lv_obj_center(label);

    if (cb != NULL) {
        nomi_button_ctx_t *ctx = malloc(sizeof *ctx);
        if (ctx == NULL) {
            lv_obj_delete(button);
            return NULL;
        }
        ctx->cb = cb;
        ctx->user_ctx = user_ctx;
        lv_obj_add_event_cb(button, button_event_cb, LV_EVENT_CLICKED, ctx);
        lv_obj_add_event_cb(button, button_delete_cb, LV_EVENT_DELETE, ctx);
    }
    return button;
}

lv_obj_t *nomi_card_create(lv_obj_t *parent)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *card = lv_obj_create(parent);
    if (card == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(card);
    lv_obj_set_style_bg_color(card, core_ui_color(CORE_UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, core_ui_color(CORE_UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_pad_all(card, 20, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

lv_obj_t *nomi_list_create(lv_obj_t *parent)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *list = lv_obj_create(parent);
    if (list == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(list);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 0, 0);
    lv_obj_set_style_pad_row(list, 14, 0);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    return list;
}

lv_obj_t *nomi_progress_ring_create(lv_obj_t *parent, int32_t size,
                                    int32_t width)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL || size < 24 || size > 466 || width < 2
        || width > size / 2) {
        return NULL;
    }
    lv_obj_t *arc = lv_arc_create(parent);
    if (arc == NULL) {
        return NULL;
    }
    lv_obj_set_size(arc, size, size);
    lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, core_ui_color(CORE_UI_COLOR_ACCENT_SOFT),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, core_ui_color(CORE_UI_COLOR_ACCENT),
                               LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    return arc;
}

void nomi_progress_ring_set_value(lv_obj_t *ring, int32_t value)
{
    assert(core_ui_is_ui_task());
    if (ring == NULL) {
        return;
    }
    if (value < 0) {
        value = 0;
    } else if (value > 100) {
        value = 100;
    }
    lv_arc_set_value(ring, value);
}

lv_obj_t *nomi_status_create(lv_obj_t *parent, nomi_status_kind_t kind)
{
    assert(core_ui_is_ui_task());
    if (parent == NULL) {
        return NULL;
    }
    if (kind != NOMI_STATUS_LOADING && kind != NOMI_STATUS_EMPTY
        && kind != NOMI_STATUS_ERROR && kind != NOMI_STATUS_READY) {
        kind = NOMI_STATUS_EMPTY;
    }
    const char *icon = LV_SYMBOL_LIST;
    const char *text = "暂无内容";
    core_ui_color_role_t color = CORE_UI_COLOR_TEXT_MUTED;
    if (kind == NOMI_STATUS_LOADING) {
        icon = LV_SYMBOL_REFRESH;
        text = "加载中…";
    } else if (kind == NOMI_STATUS_READY) {
        icon = LV_SYMBOL_OK;
        text = "就绪";
        color = CORE_UI_COLOR_SUCCESS;
    } else if (kind == NOMI_STATUS_ERROR) {
        icon = LV_SYMBOL_WARNING;
        text = "出错了";
        color = CORE_UI_COLOR_DANGER;
    }

    lv_obj_t *status = lv_obj_create(parent);
    if (status == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(status);
    lv_obj_set_style_bg_opa(status, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(status, 0, 0);
    lv_obj_set_style_pad_all(status, 0, 0);
    lv_obj_set_style_pad_row(status, 6, 0);
    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(status, LV_SIZE_CONTENT, LV_SIZE_CONTENT);

    lv_obj_t *icon_label = lv_label_create(status);
    if (icon_label == NULL) {
        lv_obj_delete(status);
        return NULL;
    }
    lv_label_set_text(icon_label, icon);
    lv_obj_set_style_text_font(icon_label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(icon_label, core_ui_color(color), 0);

    lv_obj_t *text_label = lv_label_create(status);
    if (text_label == NULL) {
        lv_obj_delete(status);
        return NULL;
    }
    lv_label_set_text(text_label, text);
    lv_obj_set_style_text_font(text_label, theme_font(CORE_UI_FONT_CAPTION), 0);
    lv_obj_set_style_text_color(text_label, core_ui_color(color), 0);
    return status;
}

void nomi_status_set_text(lv_obj_t *status, const char *text)
{
    assert(core_ui_is_ui_task());
    if (status == NULL || text == NULL || lv_obj_get_child_count(status) < 2) {
        return;
    }
    lv_obj_t *label = lv_obj_get_child(status, 1);
    if (label != NULL) {
        lv_label_set_text(label, text);
    }
}
