#ifndef NOMI_UI_PORT_H
#define NOMI_UI_PORT_H

#include <stdbool.h>

void core_ui_port_lock(void);
void core_ui_port_unlock(void);
bool core_ui_port_is_ui_task(void);
void core_ui_port_bind_ui_task(void);

#endif
