#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/errors.h"
#include "nomi/ui_internal.h"
#include "nomi/ui_port.h"

typedef struct {
    core_ui_cb_t cb;
    void *arg;
} scope_entry_t;

typedef struct {
    core_ui_scope_cleanup_fn_t fn;
    void *arg;
} scope_cleanup_t;

typedef struct scope_data {
    scope_entry_t queue[CORE_UI_SCOPE_QUEUE_DEPTH];
    size_t head;
    size_t count;
    scope_cleanup_t cleanups[CORE_UI_SCOPE_CLEANUP_MAX];
    size_t cleanup_count;
    uintptr_t token;
    struct scope_data *next;
} scope_data_t;

static scope_data_t *g_live_scopes;
static uintptr_t g_next_token = 16u;

static scope_data_t *find_live_locked(const core_ui_scope_t *scope)
{
    uintptr_t token = (uintptr_t)scope;
    if (token == 0) {
        return NULL;
    }
    for (scope_data_t *live = g_live_scopes; live != NULL;
         live = live->next) {
        if (live->token == token) {
            return live;
        }
    }
    return NULL;
}

bool core_ui_is_ui_task(void)
{
    return core_ui_port_is_ui_task();
}

core_ui_scope_t *core_ui_scope_create(void)
{
    assert(core_ui_is_ui_task());
    scope_data_t *data = calloc(1, sizeof *data);
    if (data == NULL) {
        return NULL;
    }
    core_ui_port_lock();
    uintptr_t token = g_next_token;
    g_next_token += 16u;
    if (g_next_token <= token) {
        g_next_token = 16u;
    }
    data->token = token;
    data->next = g_live_scopes;
    g_live_scopes = data;
    core_ui_port_unlock();
    return (core_ui_scope_t *)(uintptr_t)token;
}

void core_ui_scope_destroy(core_ui_scope_t *scope)
{
    if (scope == NULL) {
        return;
    }
    assert(core_ui_is_ui_task());
    uintptr_t token = (uintptr_t)scope;
    scope_data_t *found = NULL;
    scope_cleanup_t cleanups[CORE_UI_SCOPE_CLEANUP_MAX];
    size_t cleanup_count = 0;
    core_ui_port_lock();
    scope_data_t **link = &g_live_scopes;
    while (*link != NULL) {
        if ((*link)->token == token) {
            found = *link;
            *link = found->next;
            break;
        }
        link = &(*link)->next;
    }
    if (found) {
        cleanup_count = found->cleanup_count;
        if (cleanup_count > CORE_UI_SCOPE_CLEANUP_MAX) {
            cleanup_count = CORE_UI_SCOPE_CLEANUP_MAX;
        }
        for (size_t i = 0; i < cleanup_count; ++i) {
            cleanups[i] = found->cleanups[i];
        }
        memset(found->queue, 0, sizeof found->queue);
        found->head = 0;
        found->count = 0;
        found->cleanup_count = 0;
        found->next = NULL;
    }
    core_ui_port_unlock();
    for (size_t i = 0; i < cleanup_count; ++i) {
        if (cleanups[i].fn != NULL) {
            cleanups[i].fn(cleanups[i].arg);
        }
    }
    free(found);
}

esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg)
{
    if (scope == NULL || cb == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    core_ui_port_lock();
    scope_data_t *data = find_live_locked(scope);
    if (data == NULL) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (data->count >= CORE_UI_SCOPE_QUEUE_DEPTH) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    size_t tail = (data->head + data->count) % CORE_UI_SCOPE_QUEUE_DEPTH;
    data->queue[tail].cb = cb;
    data->queue[tail].arg = arg;
    data->count += 1;
    core_ui_port_unlock();
    return ESP_OK;
}

esp_err_t core_ui_scope_process(core_ui_scope_t *scope)
{
    if (scope == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!core_ui_port_is_ui_task()) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    for (;;) {
        scope_entry_t entry;
        core_ui_port_lock();
        scope_data_t *data = find_live_locked(scope);
        if (data == NULL) {
            core_ui_port_unlock();
            return ESP_ERR_NOMI_NOT_READY;
        }
        if (data->count == 0) {
            core_ui_port_unlock();
            return ESP_OK;
        }
        entry = data->queue[data->head];
        data->head = (data->head + 1) % CORE_UI_SCOPE_QUEUE_DEPTH;
        data->count -= 1;
        core_ui_port_unlock();
        if (entry.cb != NULL) {
            entry.cb(entry.arg);
        }
    }
}

esp_err_t core_ui_scope_add_cleanup(core_ui_scope_t *scope,
                                    core_ui_scope_cleanup_fn_t fn, void *arg)
{
    if (scope == NULL || fn == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!core_ui_port_is_ui_task()) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    core_ui_port_lock();
    scope_data_t *data = find_live_locked(scope);
    if (data == NULL) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_NOT_READY;
    }
    for (size_t i = 0; i < data->cleanup_count; ++i) {
        if (data->cleanups[i].fn == fn && data->cleanups[i].arg == arg) {
            core_ui_port_unlock();
            return ESP_ERR_NOMI_CONFLICT;
        }
    }
    if (data->cleanup_count >= CORE_UI_SCOPE_CLEANUP_MAX) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    data->cleanups[data->cleanup_count].fn = fn;
    data->cleanups[data->cleanup_count].arg = arg;
    data->cleanup_count += 1;
    core_ui_port_unlock();
    return ESP_OK;
}

esp_err_t core_ui_scope_remove_cleanup(core_ui_scope_t *scope,
                                       core_ui_scope_cleanup_fn_t fn,
                                       void *arg)
{
    if (scope == NULL || fn == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!core_ui_port_is_ui_task()) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    core_ui_port_lock();
    scope_data_t *data = find_live_locked(scope);
    if (data == NULL) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_NOT_READY;
    }
    for (size_t i = 0; i < data->cleanup_count; ++i) {
        if (data->cleanups[i].fn == fn && data->cleanups[i].arg == arg) {
            for (size_t j = i + 1; j < data->cleanup_count; ++j) {
                data->cleanups[j - 1] = data->cleanups[j];
            }
            data->cleanup_count -= 1;
            core_ui_port_unlock();
            return ESP_OK;
        }
    }
    core_ui_port_unlock();
    return ESP_ERR_NOMI_NOT_FOUND;
}

esp_err_t core_ui_scope_cancel(core_ui_scope_t *scope, core_ui_cb_t cb,
                               void *arg)
{
    if (scope == NULL || cb == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!core_ui_port_is_ui_task()) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    core_ui_port_lock();
    scope_data_t *data = find_live_locked(scope);
    if (data == NULL) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_NOT_READY;
    }
    size_t kept = 0;
    for (size_t i = 0; i < data->count; ++i) {
        size_t read = (data->head + i) % CORE_UI_SCOPE_QUEUE_DEPTH;
        scope_entry_t entry = data->queue[read];
        if (entry.cb == cb && entry.arg == arg) {
            continue;
        }
        size_t write = (data->head + kept) % CORE_UI_SCOPE_QUEUE_DEPTH;
        data->queue[write] = entry;
        kept += 1;
    }
    data->count = kept;
    core_ui_port_unlock();
    return ESP_OK;
}
