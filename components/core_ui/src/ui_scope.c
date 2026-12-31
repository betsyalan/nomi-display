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

typedef struct scope_data {
    scope_entry_t queue[CORE_UI_SCOPE_QUEUE_DEPTH];
    size_t head;
    size_t count;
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
        memset(found->queue, 0, sizeof found->queue);
        found->head = 0;
        found->count = 0;
        found->next = NULL;
    }
    core_ui_port_unlock();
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
