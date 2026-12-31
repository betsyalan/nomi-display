#ifndef NOMI_UI_THEME_H
#define NOMI_UI_THEME_H

#include "lvgl.h"
#include "nomi/ui.h"

/* Theme/font queries; valid only in the UI task. */
const lv_font_t *core_ui_font(core_ui_font_role_t role);
lv_color_t core_ui_color(core_ui_color_role_t role);

#endif
