#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/errors.h"
#include "nomi/ui_internal.h"
#include "nomi/ui_port.h"

typedef struct {
    core_ui_cb_t cb;
    void *arg;
} scope_entry_t;

struct core_ui_scope {
    scope_entry_t queue[CORE_UI_SCOPE_QUEUE_DEPTH];
    size_t head;
    size_t count;
    struct core_ui_scope *next;
};

static core_ui_scope_t *g_live_scopes;

static bool scope_is_live_locked(const core_ui_scope_t *scope)
{
    for (const core_ui_scope_t *live = g_live_scopes; live != NULL;
         live = live->next) {
        if (live == scope) {
            return true;
        }
    }
    return false;
}

bool core_ui_is_ui_task(void)
{
    return core_ui_port_is_ui_task();
}

core_ui_scope_t *core_ui_scope_create(void)
{
    core_ui_scope_t *scope = calloc(1, sizeof *scope);
    if (scope == NULL) {
        return NULL;
    }
    core_ui_port_lock();
    scope->next = g_live_scopes;
    g_live_scopes = scope;
    core_ui_port_unlock();
    return scope;
}

void core_ui_scope_destroy(core_ui_scope_t *scope)
{
    if (scope == NULL) {
        return;
    }
    bool found = false;
    core_ui_port_lock();
    core_ui_scope_t **link = &g_live_scopes;
    while (*link != NULL) {
        if (*link == scope) {
            *link = scope->next;
            found = true;
            break;
        }
        link = &(*link)->next;
    }
    if (found) {
        memset(scope->queue, 0, sizeof scope->queue);
        scope->head = 0;
        scope->count = 0;
        scope->next = NULL;
    }
    core_ui_port_unlock();
    if (found) {
        free(scope);
    }
}

esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg)
{
    if (scope == NULL || cb == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    core_ui_port_lock();
    if (!scope_is_live_locked(scope)) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (scope->count >= CORE_UI_SCOPE_QUEUE_DEPTH) {
        core_ui_port_unlock();
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    size_t tail = (scope->head + scope->count) % CORE_UI_SCOPE_QUEUE_DEPTH;
    scope->queue[tail].cb = cb;
    scope->queue[tail].arg = arg;
    scope->count += 1;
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
        if (!scope_is_live_locked(scope)) {
            core_ui_port_unlock();
            return ESP_ERR_NOMI_NOT_READY;
        }
        if (scope->count == 0) {
            core_ui_port_unlock();
            return ESP_OK;
        }
        entry = scope->queue[scope->head];
        scope->head = (scope->head + 1) % CORE_UI_SCOPE_QUEUE_DEPTH;
        scope->count -= 1;
        core_ui_port_unlock();
        if (entry.cb != NULL) {
            entry.cb(entry.arg);
        }
    }
}
