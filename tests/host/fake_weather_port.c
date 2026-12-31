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

void fake_weather_port_init(fake_weather_port_t *fake)
{
    memset(fake, 0, sizeof *fake);
    fake->cache_write_result = ESP_OK;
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
