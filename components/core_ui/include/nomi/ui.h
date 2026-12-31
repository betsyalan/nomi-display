#ifndef NOMI_UI_H
#define NOMI_UI_H

#include <stdbool.h>
#include <stddef.h>

#include "nomi/errors.h"

typedef struct core_ui_scope core_ui_scope_t;
typedef void (*core_ui_cb_t)(void *arg);

bool core_ui_is_ui_task(void);
core_ui_scope_t *core_ui_scope_create(void);
void core_ui_scope_destroy(core_ui_scope_t *scope);
esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg);

#endif
