#ifndef NOMI_UI_H
#define NOMI_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef struct core_ui_scope core_ui_scope_t;
typedef void (*core_ui_cb_t)(void *arg);

/* Opaque LVGL object handle; matches LVGL 9's struct _lv_obj_t. Source that
   creates or inspects objects includes lvgl.h for the full definition. */
typedef struct _lv_obj_t lv_obj_t;

typedef struct {
    uint16_t width, height;
    uint16_t safe_x, safe_y, safe_w, safe_h;
    bool round;
} core_ui_screen_info_t;

typedef enum {
    CORE_UI_FONT_BODY = 0,
    CORE_UI_FONT_TITLE,
    CORE_UI_FONT_H1,
    CORE_UI_FONT_CAPTION,
    CORE_UI_FONT_LABEL_BOLD,
} core_ui_font_role_t;

typedef enum {
    CORE_UI_COLOR_BG = 0,
    CORE_UI_COLOR_TEXT,
    CORE_UI_COLOR_TEXT_MUTED,
    CORE_UI_COLOR_ACCENT,
    CORE_UI_COLOR_SURFACE,
    CORE_UI_COLOR_DANGER,
    CORE_UI_COLOR_SUCCESS,
    CORE_UI_COLOR_WARNING,
    CORE_UI_COLOR_SURFACE_RAISED,
    CORE_UI_COLOR_BORDER,
    CORE_UI_COLOR_TEXT_SECONDARY,
    CORE_UI_COLOR_ACCENT_SOFT,
} core_ui_color_role_t;

bool core_ui_is_ui_task(void);
const core_ui_screen_info_t *core_ui_screen_info(void);
core_ui_scope_t *core_ui_scope_create(void);
void core_ui_scope_destroy(core_ui_scope_t *scope);
esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg);

#endif
