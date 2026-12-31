#ifndef NOMI_UI_TARGET_H
#define NOMI_UI_TARGET_H

#include "lvgl.h"
#include "nomi/ui_internal.h"

esp_err_t core_ui_display_init(lv_display_t **out_display);
esp_err_t core_ui_touch_init(lv_display_t *display);
uint32_t core_ui_display_flush_count(void);

#endif
