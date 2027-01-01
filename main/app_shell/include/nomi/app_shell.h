#ifndef NOMI_APP_SHELL_H
#define NOMI_APP_SHELL_H

#include <stdbool.h>
#include <stddef.h>

#include "app_sdk.h"
#include "nomi/errors.h"

/* Internal to main/app_shell and its future UI/control integration. */
typedef struct {
    const app_descriptor_t *const *descriptors;
    size_t descriptor_count;
} app_shell_config_t;

typedef enum {
    APP_SHELL_FOREGROUND_NONE = 0,
    APP_SHELL_FOREGROUND_LAUNCHER,
    APP_SHELL_FOREGROUND_APP,
    APP_SHELL_FOREGROUND_SYSTEM,
} app_shell_foreground_kind_t;

typedef enum {
    APP_SHELL_SYSTEM_ORIGIN_NONE = 0,
    APP_SHELL_SYSTEM_ORIGIN_LAUNCHER,
    APP_SHELL_SYSTEM_ORIGIN_APP,
} app_shell_system_origin_t;

typedef enum {
    APP_STATE_UNKNOWN = -1,
    APP_STATE_REGISTERED = 0,
    APP_STATE_DISABLED,
    APP_STATE_INACTIVE,
    APP_STATE_ACTIVATING,
    APP_STATE_ACTIVE,
    APP_STATE_DEACTIVATING,
    APP_STATE_FAILED,
} app_shell_app_state_t;

esp_err_t app_registry_reset(const app_descriptor_t *const *descriptors,
                             size_t count);
size_t app_registry_count(void);
const app_descriptor_t *app_registry_get(size_t index);

esp_err_t app_shell_configure(const app_shell_config_t *config);
esp_err_t app_shell_start(void);
esp_err_t app_shell_activate(const char *app_id);
esp_err_t app_shell_show_launcher(void);
esp_err_t app_shell_show_system_page(void);
esp_err_t app_shell_system_back(void);
const char *app_shell_return_app_id(void);
app_shell_system_origin_t app_shell_system_origin(void);
app_shell_app_state_t app_shell_app_state(const char *app_id);
const app_descriptor_t *app_shell_active(void);
app_shell_foreground_kind_t app_shell_foreground(void);
esp_err_t app_shell_set_enabled(const char *app_id, bool enabled);
esp_err_t app_shell_set_order(const char *const *ordered_ids, size_t count);
size_t app_shell_visible_count(void);
const app_descriptor_t *app_shell_visible_get(size_t index);
bool app_shell_is_enabled(const char *app_id);
esp_err_t app_shell_process_ui(void);

#endif
