#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/app_ctx_internal.h"
#include "nomi/app_shell.h"
#include "nomi/config_internal.h"

typedef struct {
    const app_descriptor_t *descriptor;
    app_shell_app_state_t state;
} shell_app_t;

static shell_app_t *g_apps;
static size_t g_app_count;
static core_config_apps_state_t g_apps_state;
static bool g_configured;
static bool g_started;
static const app_descriptor_t *g_active;
static app_ctx_t g_ctx;
static app_shell_foreground_kind_t g_foreground = APP_SHELL_FOREGROUND_NONE;

static char *dup_text(const char *text)
{
    if (text == NULL) {
        return NULL;
    }
    size_t len = strlen(text) + 1;
    char *copy = malloc(len);
    if (copy != NULL) {
        memcpy(copy, text, len);
    }
    return copy;
}

static void shell_reset(void)
{
    free(g_apps);
    g_apps = NULL;
    g_app_count = 0;
    core_config_apps_state_free(&g_apps_state);
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_foreground = APP_SHELL_FOREGROUND_NONE;
    g_started = false;
}

static size_t find_app_index(const char *app_id)
{
    if (app_id == NULL) {
        return g_app_count;
    }
    for (size_t i = 0; i < g_app_count; ++i) {
        if (g_apps[i].descriptor != NULL
            && strcmp(g_apps[i].descriptor->id, app_id) == 0) {
            return i;
        }
    }
    return g_app_count;
}

static bool app_enabled_by_state(const app_descriptor_t *descriptor)
{
    for (size_t i = 0; i < g_apps_state.enabled_count; ++i) {
        if (strcmp(g_apps_state.enabled[i].app_id, descriptor->id) == 0) {
            return g_apps_state.enabled[i].enabled;
        }
    }
    return descriptor->default_enabled;
}

static bool same_optional_id(const char *left, const char *right)
{
    if (left == NULL || right == NULL) {
        return left == right;
    }
    return strcmp(left, right) == 0;
}

static esp_err_t persist_current(const char *app_id, uint32_t *out_generation)
{
    if (same_optional_id(g_apps_state.current, app_id)) {
        if (out_generation != NULL) {
            *out_generation = g_apps_state.generation;
        }
        return ESP_OK;
    }
    char *copy = app_id != NULL ? dup_text(app_id) : NULL;
    if (app_id != NULL && copy == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char *old = g_apps_state.current;
    g_apps_state.current = copy;
    uint32_t generation = g_apps_state.generation;
    esp_err_t error = core_config_apps_state_save(&g_apps_state, &generation);
    if (error != ESP_OK) {
        g_apps_state.current = old;
        free(copy);
        return error;
    }
    g_apps_state.generation = generation;
    free(old);
    if (out_generation != NULL) {
        *out_generation = generation;
    }
    return ESP_OK;
}

static void deactivate_active(void)
{
    if (g_active == NULL) {
        return;
    }
    size_t index = find_app_index(g_active->id);
    if (index < g_app_count) {
        g_apps[index].state = APP_STATE_DEACTIVATING;
    }
    if (g_active->deactivate != NULL) {
        g_active->deactivate(&g_ctx);
    }
    if (index < g_app_count) {
        g_apps[index].state = APP_STATE_INACTIVE;
    }
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
}

static void shell_config_listener(const char *app_id, void *ctx)
{
    (void)ctx;
    if (app_id == NULL || g_active == NULL || !g_started) {
        return;
    }
    if (strcmp(app_id, g_active->id) != 0 || g_active->on_config == NULL) {
        return;
    }
    g_active->on_config(&g_ctx);
}

esp_err_t app_shell_configure(const app_shell_config_t *config)
{
    if (config == NULL
        || (config->descriptor_count > 0 && config->descriptors == NULL)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    shell_reset();
    g_configured = false;
    esp_err_t error = app_registry_reset(config->descriptors,
                                         config->descriptor_count);
    if (error != ESP_OK) {
        return error;
    }
    g_configured = true;
    return ESP_OK;
}

esp_err_t app_shell_start(void)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (g_started) {
        return ESP_OK;
    }
    size_t registry_count = app_registry_count();
    g_apps = calloc(registry_count > 0 ? registry_count : 1, sizeof *g_apps);
    if (g_apps == NULL) {
        return ESP_ERR_NO_MEM;
    }
    for (size_t i = 0; i < registry_count; ++i) {
        const app_descriptor_t *descriptor = app_registry_get(i);
        if (descriptor == NULL) {
            continue;
        }
        if (core_config_register_app(descriptor->id, descriptor->settings_version,
                                     descriptor->settings,
                                     descriptor->settings_count) != ESP_OK) {
            continue;
        }
        g_apps[g_app_count].descriptor = descriptor;
        g_apps[g_app_count].state = APP_STATE_REGISTERED;
        g_app_count += 1;
    }
    esp_err_t error = core_config_apps_state_load(&g_apps_state);
    if (error == ESP_ERR_NOMI_SCHEMA_VERSION) {
        memset(&g_apps_state, 0, sizeof g_apps_state);
        error = ESP_OK;
    }
    if (error != ESP_OK) {
        shell_reset();
        return error;
    }
    for (size_t i = 0; i < g_app_count; ++i) {
        g_apps[i].state = app_enabled_by_state(g_apps[i].descriptor)
                              ? APP_STATE_INACTIVE
                              : APP_STATE_DISABLED;
    }
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
    g_started = true;
    error = core_config_add_listener(shell_config_listener, NULL);
    if (error != ESP_OK) {
        shell_reset();
        return error;
    }
    if (g_apps_state.current != NULL) {
        size_t current_index = find_app_index(g_apps_state.current);
        if (current_index < g_app_count
            && g_apps[current_index].state != APP_STATE_DISABLED) {
            (void)app_shell_activate(g_apps_state.current);
        } else {
            error = persist_current(NULL, NULL);
            if (error != ESP_OK) {
                shell_reset();
                return error;
            }
        }
    }
    return ESP_OK;
}

esp_err_t app_shell_activate(const char *app_id)
{
    if (!g_started) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (app_id == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t index = find_app_index(app_id);
    if (index >= g_app_count) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    shell_app_t *target = &g_apps[index];
    if (!app_enabled_by_state(target->descriptor)) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (g_active == target->descriptor && target->state == APP_STATE_ACTIVE) {
        return ESP_OK;
    }
    if (g_active != NULL) {
        deactivate_active();
    }
    target->state = APP_STATE_ACTIVATING;
    g_ctx.app_id = target->descriptor->id;
    esp_err_t error = target->descriptor->activate(&g_ctx);
    if (error != ESP_OK) {
        target->state = APP_STATE_DEACTIVATING;
        if (target->descriptor->deactivate != NULL) {
            target->descriptor->deactivate(&g_ctx);
        }
        target->state = APP_STATE_FAILED;
        g_ctx.app_id = NULL;
        g_active = NULL;
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        (void)persist_current(NULL, NULL);
        return error;
    }
    error = persist_current(target->descriptor->id, NULL);
    if (error != ESP_OK) {
        target->state = APP_STATE_DEACTIVATING;
        if (target->descriptor->deactivate != NULL) {
            target->descriptor->deactivate(&g_ctx);
        }
        target->state = APP_STATE_INACTIVE;
        g_ctx.app_id = NULL;
        g_active = NULL;
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        return error;
    }
    target->state = APP_STATE_ACTIVE;
    g_active = target->descriptor;
    g_foreground = APP_SHELL_FOREGROUND_APP;
    return ESP_OK;
}

esp_err_t app_shell_show_launcher(void)
{
    if (!g_started) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    deactivate_active();
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
    return ESP_OK;
}

esp_err_t app_shell_show_system_page(void)
{
    return app_shell_show_launcher();
}

app_shell_app_state_t app_shell_app_state(const char *app_id)
{
    size_t index = find_app_index(app_id);
    if (index >= g_app_count) {
        return APP_STATE_UNKNOWN;
    }
    return g_apps[index].state;
}

const app_descriptor_t *app_shell_active(void)
{
    return g_active;
}

app_shell_foreground_kind_t app_shell_foreground(void)
{
    return g_foreground;
}
