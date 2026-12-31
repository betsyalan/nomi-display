#include <stdio.h>
#include <string.h>

#include "fake_weather_port.h"

static void fake_lock(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    fake->lock_depth += 1;
    fake->lock_calls += 1;
}

static void fake_unlock(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    fake->lock_depth -= 1;
    fake->unlock_calls += 1;
}

static uint64_t fake_now_ms(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    return fake->now_ms;
}

static bool fake_time_valid(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    return fake->time_valid;
}

static int64_t fake_now_epoch(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    return fake->now_epoch;
}

static bool fake_network_ready(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    return fake->network_ready;
}

static esp_err_t fake_http_get(void *ctx, core_net_http_get_t *io)
{
    fake_weather_port_t *fake = ctx;
    int index = fake->http_calls;
    if (index >= 8) {
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    fake->http_calls += 1;
    (void)snprintf(fake->last_url, sizeof fake->last_url, "%s", io->url);
    (void)snprintf(fake->urls[index], sizeof fake->urls[index], "%s", io->url);
    if (io->accept != NULL) {
        (void)snprintf(fake->last_accept, sizeof fake->last_accept, "%s",
                       io->accept);
    }
    fake->last_timeout_ms = io->timeout_ms;
    esp_err_t result = fake->http_results[index];
    if (result != ESP_OK) {
        return result;
    }
    size_t len = fake->http_body_lens[index];
    if (len > io->response_cap) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (len > 0) {
        memcpy(io->response_buf, fake->http_bodies[index], len);
    }
    io->response_len = len;
    io->http_status = fake->http_statuses[index];
    if (fake->http_hook != NULL) {
        fake->http_hook(fake->http_hook_arg);
    }
    return ESP_OK;
}

static esp_err_t fake_cache_load(void *ctx, uint8_t *buf, size_t cap,
                                 size_t *out_len)
{
    fake_weather_port_t *fake = ctx;
    if (!fake->cache_present) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (fake->cache_len > cap) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    memcpy(buf, fake->cache_buf, fake->cache_len);
    *out_len = fake->cache_len;
    return ESP_OK;
}

static esp_err_t fake_cache_write(void *ctx, const uint8_t *data, size_t len)
{
    fake_weather_port_t *fake = ctx;
    fake->cache_write_calls += 1;
    if (fake->cache_write_result != ESP_OK) {
        return fake->cache_write_result;
    }
    if (len > sizeof fake->cache_buf) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    memcpy(fake->cache_buf, data, len);
    fake->cache_len = len;
    fake->cache_present = true;
    fake->cache_written = true;
    return ESP_OK;
}

static bool fake_is_ui_task(void *ctx)
{
    fake_weather_port_t *fake = ctx;
    return fake->ui_task;
}

static esp_err_t fake_scope_post(void *ctx, core_ui_scope_t *scope,
                                 core_ui_cb_t cb, void *arg)
{
    fake_weather_port_t *fake = ctx;
    if (fake->post_count >= 32) {
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    fake->posts[fake->post_count].scope = scope;
    fake->posts[fake->post_count].cb = cb;
    fake->posts[fake->post_count].arg = arg;
    fake->post_count += 1;
    return ESP_OK;
}

static esp_err_t fake_scope_cleanup_add(void *ctx, core_ui_scope_t *scope,
                                        weather_scope_cleanup_fn_t fn, void *arg)
{
    fake_weather_port_t *fake = ctx;
    if (fake->cleanup_count >= 8) {
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    fake->cleanups[fake->cleanup_count].scope = scope;
    fake->cleanups[fake->cleanup_count].fn = fn;
    fake->cleanups[fake->cleanup_count].arg = arg;
    fake->cleanup_count += 1;
    return ESP_OK;
}

static esp_err_t fake_scope_cleanup_remove(void *ctx, core_ui_scope_t *scope,
                                           weather_scope_cleanup_fn_t fn,
                                           void *arg)
{
    fake_weather_port_t *fake = ctx;
    if (fake->scope_cleanup_remove_result != ESP_OK) {
        return fake->scope_cleanup_remove_result;
    }
    for (int i = 0; i < fake->cleanup_count; ++i) {
        if (fake->cleanups[i].scope == scope && fake->cleanups[i].fn == fn
            && fake->cleanups[i].arg == arg) {
            for (int j = i + 1; j < fake->cleanup_count; ++j) {
                fake->cleanups[j - 1] = fake->cleanups[j];
            }
            fake->cleanup_count -= 1;
            return ESP_OK;
        }
    }
    return ESP_ERR_NOMI_NOT_FOUND;
}

static esp_err_t fake_scope_cancel(void *ctx, core_ui_scope_t *scope,
                                   core_ui_cb_t cb, void *arg)
{
    fake_weather_port_t *fake = ctx;
    if (fake->scope_cancel_result != ESP_OK) {
        return fake->scope_cancel_result;
    }
    int kept = 0;
    for (int i = 0; i < fake->post_count; ++i) {
        if (fake->posts[i].scope == scope && fake->posts[i].cb == cb
            && fake->posts[i].arg == arg) {
            continue;
        }
        fake->posts[kept++] = fake->posts[i];
    }
    fake->post_count = kept;
    return ESP_OK;
}

bool fake_weather_scope_process(fake_weather_port_t *fake)
{
    for (int guard = 0; guard < 64 && fake->post_count > 0; ++guard) {
        core_ui_cb_t cb = fake->posts[0].cb;
        void *arg = fake->posts[0].arg;
        for (int i = 1; i < fake->post_count; ++i) {
            fake->posts[i - 1] = fake->posts[i];
        }
        fake->post_count -= 1;
        if (cb != NULL) {
            cb(arg);
        }
    }
    return fake->post_count == 0;
}

void fake_weather_scope_destroy(fake_weather_port_t *fake,
                                core_ui_scope_t *scope)
{
    int kept = 0;
    for (int i = 0; i < fake->post_count; ++i) {
        if (fake->posts[i].scope == scope) {
            continue;
        }
        fake->posts[kept++] = fake->posts[i];
    }
    fake->post_count = kept;
    for (int i = 0; i < fake->cleanup_count; ++i) {
        if (fake->cleanups[i].scope != scope) {
            continue;
        }
        weather_scope_cleanup_fn_t fn = fake->cleanups[i].fn;
        void *arg = fake->cleanups[i].arg;
        for (int j = i + 1; j < fake->cleanup_count; ++j) {
            fake->cleanups[j - 1] = fake->cleanups[j];
        }
        fake->cleanup_count -= 1;
        if (fn != NULL) {
            fn(arg);
        }
        i -= 1;
    }
}

void fake_weather_port_init(fake_weather_port_t *fake)
{
    memset(fake, 0, sizeof *fake);
    fake->cache_write_result = ESP_OK;
    fake->scope_cancel_result = ESP_OK;
    fake->scope_cleanup_remove_result = ESP_OK;
    fake->ui_task = true;
    for (int i = 0; i < 8; ++i) {
        fake->http_results[i] = ESP_ERR_NOMI_UNAVAILABLE;
        fake->http_statuses[i] = 200;
    }
    fake->port.ctx = fake;
    fake->port.lock = fake_lock;
    fake->port.unlock = fake_unlock;
    fake->port.now_ms = fake_now_ms;
    fake->port.time_valid = fake_time_valid;
    fake->port.now_epoch = fake_now_epoch;
    fake->port.network_ready = fake_network_ready;
    fake->port.http_get = fake_http_get;
    fake->port.cache_load = fake_cache_load;
    fake->port.cache_write = fake_cache_write;
    fake->port.is_ui_task = fake_is_ui_task;
    fake->port.scope_post = fake_scope_post;
    fake->port.scope_cleanup_add = fake_scope_cleanup_add;
    fake->port.scope_cleanup_remove = fake_scope_cleanup_remove;
    fake->port.scope_cancel = fake_scope_cancel;
}

void fake_weather_port_set_http(fake_weather_port_t *fake, int index,
                               const char *body, int status, esp_err_t result)
{
    if (index < 0 || index >= 8) {
        return;
    }
    fake->http_bodies[index] = body;
    fake->http_body_lens[index] = body == NULL ? 0 : strlen(body);
    fake->http_statuses[index] = status;
    fake->http_results[index] = result;
}
