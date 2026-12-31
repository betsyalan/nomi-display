#ifndef NOMI_HOST_FAKE_UI_PORT_H
#define NOMI_HOST_FAKE_UI_PORT_H

#include <stdbool.h>

#include "nomi/ui.h"

void fake_ui_port_reset(void);
void fake_ui_port_set_ui_task(bool is_ui_task);
void fake_ui_port_set_root_create_fail(bool fail);
int fake_ui_port_root_create_count(void);
int fake_ui_port_root_destroy_count(void);
lv_obj_t *fake_ui_port_last_root(void);

#endif
