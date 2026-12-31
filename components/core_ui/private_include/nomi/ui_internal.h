#ifndef NOMI_UI_INTERNAL_H
#define NOMI_UI_INTERNAL_H

#include "nomi/ui.h"

#define CORE_UI_SCOPE_QUEUE_DEPTH 32u

/* Runs queued callbacks in FIFO order; caller must be the UI task. */
esp_err_t core_ui_scope_process(core_ui_scope_t *scope);

#endif
