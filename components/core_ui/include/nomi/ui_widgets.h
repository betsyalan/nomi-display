#ifndef NOMI_UI_WIDGETS_H
#define NOMI_UI_WIDGETS_H

#include <stdint.h>

#include "nomi/ui_theme.h"

/* Shared UI Kit v1. All functions must be called from the UI task.
   Created objects are owned by the LVGL parent tree: delete the parent or
   call lv_obj_delete() from the UI task. Button callbacks run in the UI task;
   user_ctx is borrowed and must stay valid while the button exists. The
   library frees only its internal callback context wrapper. */

typedef void (*nomi_button_cb_t)(void *user_ctx);

typedef enum {
    NOMI_STATUS_LOADING = 0,
    NOMI_STATUS_EMPTY,
    NOMI_STATUS_ERROR,
    NOMI_STATUS_READY,
} nomi_status_kind_t;

lv_obj_t *nomi_label_create(lv_obj_t *parent, const char *text,
                            core_ui_font_role_t font,
                            core_ui_color_role_t color);
void nomi_label_set_text(lv_obj_t *label, const char *text);

lv_obj_t *nomi_button_create(lv_obj_t *parent, const char *text,
                             nomi_button_cb_t cb, void *user_ctx);

lv_obj_t *nomi_card_create(lv_obj_t *parent);
lv_obj_t *nomi_list_create(lv_obj_t *parent);

lv_obj_t *nomi_progress_ring_create(lv_obj_t *parent, int32_t size,
                                    int32_t width);
void nomi_progress_ring_set_value(lv_obj_t *ring, int32_t value);

lv_obj_t *nomi_status_create(lv_obj_t *parent, nomi_status_kind_t kind);
void nomi_status_set_text(lv_obj_t *status, const char *text);

#endif
