#ifndef TODAY_VIEW_H
#define TODAY_VIEW_H

#include "lvgl.h"
#include "today_model.h"

typedef struct today_view today_view_t;

today_view_t *today_view_create(lv_obj_t *root);
void today_view_destroy(today_view_t *view);
void today_view_set_language(today_view_t *view, today_language_t language);
void today_view_apply(today_view_t *view, const today_view_model_t *model);
unsigned today_view_object_count(const today_view_t *view);

#endif
