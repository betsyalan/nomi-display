#ifndef NOMI_UI_INTERNAL_H
#define NOMI_UI_INTERNAL_H

#include "nomi/ui.h"

#define CORE_UI_SCOPE_QUEUE_DEPTH 32u
#define CORE_UI_SCOPE_CLEANUP_MAX 8u

typedef void (*core_ui_scope_cleanup_fn_t)(void *arg);

/* Runs queued callbacks in FIFO order; caller must be the UI task. */
esp_err_t core_ui_scope_process(core_ui_scope_t *scope);
esp_err_t core_ui_scope_add_cleanup(core_ui_scope_t *scope,
                                    core_ui_scope_cleanup_fn_t fn, void *arg);
esp_err_t core_ui_scope_remove_cleanup(core_ui_scope_t *scope,
                                       core_ui_scope_cleanup_fn_t fn,
                                       void *arg);
esp_err_t core_ui_scope_cancel(core_ui_scope_t *scope, core_ui_cb_t cb,
                               void *arg);

/* App Shell root container; UI task only. */
lv_obj_t *core_ui_root_create(void);
void core_ui_root_destroy(lv_obj_t *root);

/* Display/input controls for Shell; UI task only. */
esp_err_t core_ui_display_set_brightness(uint8_t percent);
uint8_t core_ui_display_brightness(void);
esp_err_t core_ui_display_set_powered(bool on);
bool core_ui_display_is_powered(void);
uint32_t core_ui_touch_last_activity_ms(void);
bool core_ui_touch_is_pressed(void);

typedef void (*core_ui_thread_fn_t)(void *arg);

typedef struct {
    uint32_t stack_size;                     /* 0 -> 8192 */
    int priority;                            /* 0 -> 5 */
    int core_id;                             /* <0 -> 1 */
    core_ui_thread_fn_t on_thread_start;     /* UI task, once before core_ui_start returns */
    void *on_thread_start_ctx;
    core_ui_thread_fn_t on_frame;            /* UI task, each loop iteration */
    void *on_frame_ctx;
} core_ui_start_config_t;

/* Target implementation: creates the ui task and waits for its init result. */
esp_err_t core_ui_start(const core_ui_start_config_t *config);

#endif
