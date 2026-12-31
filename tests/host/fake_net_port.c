#include <stdio.h>
#include <string.h>

#include "fake_net_port.h"

static esp_err_t fake_set_credentials(void *ctx, const char *ssid,
                                      const char *password)
{
    fake_net_port_t *fake = ctx;
    fake->set_calls += 1;
    fake->set_called_under_lock = fake->lock_depth > 0;
    (void)snprintf(fake->last_ssid, sizeof fake->last_ssid, "%s", ssid);
    (void)snprintf(fake->last_password, sizeof fake->last_password, "%s",
                   password);
    return fake->set_result;
}

static esp_err_t fake_clear_credentials(void *ctx)
{
    fake_net_port_t *fake = ctx;
    fake->clear_calls += 1;
    fake->clear_called_under_lock = fake->lock_depth > 0;
    return fake->clear_result;
}

static esp_err_t fake_connect(void *ctx)
{
    fake_net_port_t *fake = ctx;
    fake->connect_calls += 1;
    fake->connect_called_under_lock = fake->lock_depth > 0;
    return fake->connect_result;
}

static void fake_schedule_retry(void *ctx, uint32_t delay_ms)
{
    fake_net_port_t *fake = ctx;
    fake->schedule_retry_calls += 1;
    fake->last_retry_delay_ms = delay_ms;
}

static void fake_cancel_retry(void *ctx)
{
    fake_net_port_t *fake = ctx;
    fake->cancel_retry_calls += 1;
}

static void fake_lock(void *ctx)
{
    fake_net_port_t *fake = ctx;
    fake->lock_depth += 1;
    fake->lock_calls += 1;
}

static void fake_unlock(void *ctx)
{
    fake_net_port_t *fake = ctx;
    fake->lock_depth -= 1;
    fake->unlock_calls += 1;
}

static esp_err_t fake_http_get(void *ctx, core_net_http_get_t *io)
{
    fake_net_port_t *fake = ctx;
    fake->http_calls += 1;
    fake->http_called_under_lock = fake->lock_depth > 0;
    (void)snprintf(fake->last_url, sizeof fake->last_url, "%s", io->url);
    fake->last_accept_null = io->accept == NULL;
    if (io->accept != NULL) {
        (void)snprintf(fake->last_accept, sizeof fake->last_accept, "%s",
                       io->accept);
    }
    fake->last_timeout_ms = io->timeout_ms;
    if (fake->http_result != ESP_OK) {
        return fake->http_result;
    }
    if (fake->http_overflow || fake->http_body_len > io->response_cap) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (fake->http_body_len > 0) {
        memcpy(io->response_buf, fake->http_body, fake->http_body_len);
    }
    io->response_len = fake->http_body_len;
    io->http_status = fake->http_status;
    return ESP_OK;
}

void fake_net_port_init(fake_net_port_t *fake)
{
    memset(fake, 0, sizeof *fake);
    fake->set_result = ESP_OK;
    fake->clear_result = ESP_OK;
    fake->connect_result = ESP_OK;
    fake->http_result = ESP_OK;
    fake->http_status = 200;
    fake->http_body = "";
    fake->http_body_len = 0;
    fake->port.ctx = fake;
    fake->port.set_credentials = fake_set_credentials;
    fake->port.clear_credentials = fake_clear_credentials;
    fake->port.connect = fake_connect;
    fake->port.schedule_retry = fake_schedule_retry;
    fake->port.cancel_retry = fake_cancel_retry;
    fake->port.lock = fake_lock;
    fake->port.unlock = fake_unlock;
    fake->port.http_get = fake_http_get;
}
