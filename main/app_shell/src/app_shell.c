#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/app_ctx_internal.h"
#include "nomi/app_shell.h"
#include "nomi/config_internal.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"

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
static const app_descriptor_t *g_return_target;
static app_shell_system_origin_t g_system_origin =
    APP_SHELL_SYSTEM_ORIGIN_NONE;
static bool g_on_config_pending;
static bool g_on_config_queued;

static void clear_navigation(void)
{
    g_return_target = NULL;
    g_system_origin = APP_SHELL_SYSTEM_ORIGIN_NONE;
}

static void destroy_ui_objects(void)
{
    if (g_ctx.scope != NULL) {
        core_ui_scope_destroy(g_ctx.scope);
        g_ctx.scope = NULL;
    }
    if (g_ctx.root != NULL) {
        core_ui_root_destroy(g_ctx.root);
        g_ctx.root = NULL;
    }
    g_on_config_pending = false;
    g_on_config_queued = false;
}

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
    destroy_ui_objects();
    free(g_apps);
    g_apps = NULL;
    g_app_count = 0;
    core_config_apps_state_free(&g_apps_state);
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_on_config_pending = false;
    g_on_config_queued = false;
    g_foreground = APP_SHELL_FOREGROUND_NONE;
    clear_navigation();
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

static bool app_id_format_valid(const char *id)
{
    if (id == NULL) {
        return false;
    }
    size_t len = strlen(id);
    if (len == 0 || len > APP_ID_MAX_LEN || id[0] < 'a' || id[0] > 'z') {
        return false;
    }
    for (size_t i = 1; i < len; ++i) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return true;
}

static esp_err_t clone_state(const core_config_apps_state_t *src,
                             core_config_apps_state_t *dst)
{
    memset(dst, 0, sizeof *dst);
    dst->generation = src->generation;
    if (src->current != NULL) {
        dst->current = dup_text(src->current);
        if (dst->current == NULL) {
            goto fail;
        }
    }
    if (src->enabled_count > 0) {
        dst->enabled = calloc(src->enabled_count, sizeof *dst->enabled);
        if (dst->enabled == NULL) {
            goto fail;
        }
        for (size_t i = 0; i < src->enabled_count; ++i) {
            dst->enabled[i].app_id = dup_text(src->enabled[i].app_id);
            if (dst->enabled[i].app_id == NULL) {
                goto fail;
            }
            dst->enabled[i].enabled = src->enabled[i].enabled;
            dst->enabled_count += 1;
        }
    }
    if (src->order_count > 0) {
        dst->order = calloc(src->order_count, sizeof *dst->order);
        if (dst->order == NULL) {
            goto fail;
        }
        for (size_t i = 0; i < src->order_count; ++i) {
            dst->order[i] = dup_text(src->order[i]);
            if (dst->order[i] == NULL) {
                goto fail;
            }
            dst->order_count += 1;
        }
    }
    return ESP_OK;

fail:
    core_config_apps_state_free(dst);
    return ESP_ERR_NO_MEM;
}

static esp_err_t state_commit(core_config_apps_state_t *candidate)
{
    uint32_t generation = g_apps_state.generation;
    candidate->generation = generation;
    esp_err_t error = core_config_apps_state_save(candidate, &generation);
    if (error != ESP_OK) {
        return error;
    }
    candidate->generation = generation;
    core_config_apps_state_free(&g_apps_state);
    g_apps_state = *candidate;
    memset(candidate, 0, sizeof *candidate);
    return ESP_OK;
}

static esp_err_t state_set_enabled_override(core_config_apps_state_t *state,
                                            const char *app_id, bool enabled)
{
    for (size_t i = 0; i < state->enabled_count; ++i) {
        if (strcmp(state->enabled[i].app_id, app_id) == 0) {
            state->enabled[i].enabled = enabled;
            return ESP_OK;
        }
    }
    char *copy = dup_text(app_id);
    if (copy == NULL) {
        return ESP_ERR_NO_MEM;
    }
    core_config_app_enabled_t *grown =
        realloc(state->enabled, (state->enabled_count + 1) * sizeof *grown);
    if (grown == NULL) {
        free(copy);
        return ESP_ERR_NO_MEM;
    }
    state->enabled = grown;
    state->enabled[state->enabled_count].app_id = copy;
    state->enabled[state->enabled_count].enabled = enabled;
    state->enabled_count += 1;
    return ESP_OK;
}

static esp_err_t state_append_order(core_config_apps_state_t *state,
                                    const char *app_id)
{
    char *copy = dup_text(app_id);
    if (copy == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char **grown = realloc(state->order, (state->order_count + 1) * sizeof *grown);
    if (grown == NULL) {
        free(copy);
        return ESP_ERR_NO_MEM;
    }
    state->order = grown;
    state->order[state->order_count] = copy;
    state->order_count += 1;
    return ESP_OK;
}

static void prune_state_to_registry(void)
{
    size_t write = 0;
    for (size_t i = 0; i < g_apps_state.enabled_count; ++i) {
        if (find_app_index(g_apps_state.enabled[i].app_id) < g_app_count) {
            if (write != i) {
                g_apps_state.enabled[write] = g_apps_state.enabled[i];
            }
            write += 1;
        } else {
            free(g_apps_state.enabled[i].app_id);
        }
    }
    g_apps_state.enabled_count = write;
    write = 0;
    for (size_t i = 0; i < g_apps_state.order_count; ++i) {
        if (find_app_index(g_apps_state.order[i]) < g_app_count) {
            if (write != i) {
                g_apps_state.order[write] = g_apps_state.order[i];
            }
            write += 1;
        } else {
            free(g_apps_state.order[i]);
        }
    }
    g_apps_state.order_count = write;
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
    destroy_ui_objects();
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
}

static void shell_on_config_deliver(void *arg)
{
    (void)arg;
    g_on_config_queued = false;
    if (!g_started || g_active == NULL || g_ctx.scope == NULL) {
        g_on_config_pending = false;
        return;
    }
    g_on_config_pending = false;
    if (g_active->on_config != NULL) {
        g_active->on_config(&g_ctx);
    }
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
    if (g_ctx.scope == NULL) {
        return;
    }
    g_on_config_pending = true;
    if (!g_on_config_queued
        && core_ui_scope_post(g_ctx.scope, shell_on_config_deliver, NULL) == ESP_OK) {
        g_on_config_queued = true;
    }
}

esp_err_t app_shell_configure(const app_shell_config_t *config)
{
    if (config == NULL
        || (config->descriptor_count > 0 && config->descriptors == NULL)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (g_active != NULL) {
        deactivate_active();
    }
    (void)core_config_remove_listener(shell_config_listener, NULL);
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
        esp_err_t register_error =
            core_config_register_app(descriptor->id, descriptor->settings_version,
                                     descriptor->settings,
                                     descriptor->settings_count);
        if (register_error == ESP_ERR_NOMI_VALIDATION) {
            /* A previous start/configure cycle may have registered this APP
               already in the current core_config state. */
            uint32_t registered_version = 0;
            if (core_config_get_app_schema_version(descriptor->id,
                                                   &registered_version) == ESP_OK
                && registered_version == descriptor->settings_version) {
                register_error = ESP_OK;
            }
        }
        if (register_error != ESP_OK) {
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
    prune_state_to_registry();
    for (size_t i = 0; i < g_app_count; ++i) {
        g_apps[i].state = app_enabled_by_state(g_apps[i].descriptor)
                              ? APP_STATE_INACTIVE
                              : APP_STATE_DISABLED;
    }
    g_active = NULL;
    g_ctx.app_id = NULL;
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
    clear_navigation();
    g_started = true;
    (void)core_config_remove_listener(shell_config_listener, NULL);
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
    clear_navigation();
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
    core_ui_scope_t *scope = core_ui_scope_create();
    if (scope == NULL) {
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        return ESP_ERR_NO_MEM;
    }
    g_ctx.scope = scope;
    lv_obj_t *root = core_ui_root_create();
    if (root == NULL) {
        core_ui_scope_destroy(g_ctx.scope);
        g_ctx.scope = NULL;
        g_on_config_pending = false;
        g_on_config_queued = false;
        target->state = APP_STATE_FAILED;
        g_ctx.app_id = NULL;
        g_active = NULL;
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        (void)persist_current(NULL, NULL);
        return ESP_ERR_NO_MEM;
    }
    g_ctx.root = root;
    target->state = APP_STATE_ACTIVATING;
    g_ctx.app_id = target->descriptor->id;
    esp_err_t error = target->descriptor->activate(&g_ctx);
    if (error != ESP_OK) {
        target->state = APP_STATE_DEACTIVATING;
        if (target->descriptor->deactivate != NULL) {
            target->descriptor->deactivate(&g_ctx);
        }
        destroy_ui_objects();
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
        destroy_ui_objects();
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
    if (g_foreground == APP_SHELL_FOREGROUND_APP && g_active != NULL) {
        g_return_target = g_active;
    }
    if (g_active != NULL) {
        deactivate_active();
    }
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
    g_system_origin = APP_SHELL_SYSTEM_ORIGIN_NONE;
    return ESP_OK;
}

esp_err_t app_shell_show_system_page(void)
{
    if (!g_started) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (g_foreground == APP_SHELL_FOREGROUND_SYSTEM) {
        return ESP_OK;
    }
    if (g_foreground == APP_SHELL_FOREGROUND_APP && g_active != NULL) {
        g_return_target = g_active;
        g_system_origin = APP_SHELL_SYSTEM_ORIGIN_APP;
    } else {
        g_system_origin = APP_SHELL_SYSTEM_ORIGIN_LAUNCHER;
    }
    if (g_active != NULL) {
        deactivate_active();
    }
    g_foreground = APP_SHELL_FOREGROUND_SYSTEM;
    return ESP_OK;
}

esp_err_t app_shell_system_back(void)
{
    if (!g_started || g_foreground != APP_SHELL_FOREGROUND_SYSTEM) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (g_system_origin == APP_SHELL_SYSTEM_ORIGIN_APP) {
        const app_descriptor_t *target = g_return_target;
        clear_navigation();
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        if (target == NULL) {
            return ESP_ERR_NOMI_NOT_FOUND;
        }
        esp_err_t error = app_shell_activate(target->id);
        if (error != ESP_OK) {
            g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
            clear_navigation();
            return error;
        }
        return ESP_OK;
    }
    if (g_system_origin == APP_SHELL_SYSTEM_ORIGIN_LAUNCHER) {
        g_system_origin = APP_SHELL_SYSTEM_ORIGIN_NONE;
        g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
        return ESP_OK;
    }
    clear_navigation();
    g_foreground = APP_SHELL_FOREGROUND_LAUNCHER;
    return ESP_OK;
}

const char *app_shell_return_app_id(void)
{
    return g_return_target != NULL ? g_return_target->id : NULL;
}

app_shell_system_origin_t app_shell_system_origin(void)
{
    return g_system_origin;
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

esp_err_t app_shell_set_enabled(const char *app_id, bool enabled)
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
    const app_descriptor_t *descriptor = g_apps[index].descriptor;
    if (app_enabled_by_state(descriptor) == enabled) {
        return ESP_OK;
    }
    core_config_apps_state_t candidate;
    esp_err_t error = clone_state(&g_apps_state, &candidate);
    if (error != ESP_OK) {
        return error;
    }
    error = state_set_enabled_override(&candidate, app_id, enabled);
    if (error != ESP_OK) {
        core_config_apps_state_free(&candidate);
        return error;
    }
    bool disable_active = !enabled && g_active != NULL
                          && strcmp(g_active->id, app_id) == 0;
    if (!enabled && g_apps_state.current != NULL
        && strcmp(g_apps_state.current, app_id) == 0) {
        free(candidate.current);
        candidate.current = NULL;
    }
    if (disable_active) {
        deactivate_active();
    }
    error = state_commit(&candidate);
    if (error != ESP_OK) {
        core_config_apps_state_free(&candidate);
        if (disable_active) {
            (void)app_shell_activate(app_id);
        }
        return error;
    }
    if (!enabled) {
        g_apps[index].state = APP_STATE_DISABLED;
    } else if (g_apps[index].state == APP_STATE_DISABLED) {
        g_apps[index].state = APP_STATE_INACTIVE;
    }
    if (!enabled && g_return_target != NULL
        && strcmp(g_return_target->id, app_id) == 0) {
        g_return_target = NULL;
    }
    return ESP_OK;
}

esp_err_t app_shell_set_order(const char *const *ordered_ids, size_t count)
{
    if (!g_started) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (count > 0 && ordered_ids == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!app_id_format_valid(ordered_ids[i])) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(ordered_ids[j], ordered_ids[i]) == 0) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    core_config_apps_state_t candidate;
    esp_err_t error = clone_state(&g_apps_state, &candidate);
    if (error != ESP_OK) {
        return error;
    }
    for (size_t i = 0; i < candidate.order_count; ++i) {
        free(candidate.order[i]);
    }
    free(candidate.order);
    candidate.order = NULL;
    candidate.order_count = 0;
    for (size_t i = 0; i < count; ++i) {
        if (find_app_index(ordered_ids[i]) >= g_app_count) {
            continue;
        }
        error = state_append_order(&candidate, ordered_ids[i]);
        if (error != ESP_OK) {
            core_config_apps_state_free(&candidate);
            return error;
        }
    }
    bool unchanged = candidate.order_count == g_apps_state.order_count;
    for (size_t i = 0; unchanged && i < candidate.order_count; ++i) {
        if (strcmp(candidate.order[i], g_apps_state.order[i]) != 0) {
            unchanged = false;
        }
    }
    if (unchanged) {
        core_config_apps_state_free(&candidate);
        return ESP_OK;
    }
    error = state_commit(&candidate);
    if (error != ESP_OK) {
        core_config_apps_state_free(&candidate);
        return error;
    }
    return ESP_OK;
}

bool app_shell_is_enabled(const char *app_id)
{
    size_t index = find_app_index(app_id);
    if (index >= g_app_count) {
        return false;
    }
    return app_enabled_by_state(g_apps[index].descriptor);
}

static int visible_compare(const void *left, const void *right)
{
    const app_descriptor_t *a = *(const app_descriptor_t *const *)left;
    const app_descriptor_t *b = *(const app_descriptor_t *const *)right;
    size_t rank_a = SIZE_MAX;
    size_t rank_b = SIZE_MAX;
    for (size_t i = 0; i < g_apps_state.order_count; ++i) {
        if (strcmp(g_apps_state.order[i], a->id) == 0) {
            rank_a = i;
        }
        if (strcmp(g_apps_state.order[i], b->id) == 0) {
            rank_b = i;
        }
    }
    if (rank_a != rank_b) {
        if (rank_a == SIZE_MAX) {
            return 1;
        }
        if (rank_b == SIZE_MAX) {
            return -1;
        }
        return rank_a < rank_b ? -1 : 1;
    }
    if (rank_a == SIZE_MAX) {
        if (a->default_order != b->default_order) {
            return a->default_order < b->default_order ? -1 : 1;
        }
        return strcmp(a->id, b->id);
    }
    return 0;
}

size_t app_shell_visible_count(void)
{
    size_t count = 0;
    for (size_t i = 0; i < g_app_count; ++i) {
        if (app_enabled_by_state(g_apps[i].descriptor)) {
            count += 1;
        }
    }
    return count;
}

const app_descriptor_t *app_shell_visible_get(size_t index)
{
    if (g_app_count == 0) {
        return NULL;
    }
    const app_descriptor_t **list = malloc(g_app_count * sizeof *list);
    if (list == NULL) {
        return NULL;
    }
    size_t count = 0;
    for (size_t i = 0; i < g_app_count; ++i) {
        if (app_enabled_by_state(g_apps[i].descriptor)) {
            list[count++] = g_apps[i].descriptor;
        }
    }
    qsort(list, count, sizeof *list, visible_compare);
    const app_descriptor_t *result = index < count ? list[index] : NULL;
    free(list);
    return result;
}

esp_err_t app_shell_process_ui(void)
{
    if (!g_started) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    for (int pass = 0; pass < 2; ++pass) {
        core_ui_scope_t *scope = g_ctx.scope;
        if (scope == NULL) {
            return ESP_OK;
        }
        if (g_on_config_pending && !g_on_config_queued) {
            if (core_ui_scope_post(scope, shell_on_config_deliver, NULL) == ESP_OK) {
                g_on_config_queued = true;
            }
        }
        esp_err_t error = core_ui_scope_process(scope);
        if (error != ESP_OK) {
            return error;
        }
        if (!(g_on_config_pending && !g_on_config_queued)) {
            break;
        }
    }
    return ESP_OK;
}
