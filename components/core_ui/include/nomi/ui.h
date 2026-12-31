#ifndef NOMI_UI_H
#define NOMI_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef struct core_ui_scope core_ui_scope_t;
typedef void (*core_ui_cb_t)(void *arg);

typedef struct {
    uint16_t width, height;
    uint16_t safe_x, safe_y, safe_w, safe_h;
    bool round;
} core_ui_screen_info_t;

bool core_ui_is_ui_task(void);
const core_ui_screen_info_t *core_ui_screen_info(void);
core_ui_scope_t *core_ui_scope_create(void);
void core_ui_scope_destroy(core_ui_scope_t *scope);
esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg);

#endif
