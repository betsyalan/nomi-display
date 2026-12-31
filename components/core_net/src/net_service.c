#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/net_internal.h"

#define CORE_NET_IP_MAX 15u

typedef struct {
    core_net_port_t port;
    core_net_network_cb_t network_cb;
    void *network_cb_ctx;
    bool initialized;
    bool configured;
    bool ip_ready;
    core_net_wifi_state_t state;
    char ip_address[16];
    int8_t rssi;
    uint8_t backoff_step;
} net_state_t;

static net_state_t s_net;

static const uint32_t s_backoff_ms[] = {1000, 2000, 4000, 8000, 16000, 30000};

static uint32_t next_backoff_locked(void)
{
    size_t count = sizeof s_backoff_ms / sizeof s_backoff_ms[0];
    size_t index = s_net.backoff_step < count ? s_net.backoff_step
                                               : count - 1;
    if (s_net.backoff_step + 1u < count) {
        s_net.backoff_step += 1u;
    }
    return s_backoff_ms[index];
}

static bool notify_ready_change(bool was_ready, bool now_ready)
{
    return was_ready != now_ready;
}

static void call_network_cb(bool ready)
{
    core_net_network_cb_t cb = s_net.network_cb;
    void *ctx = s_net.network_cb_ctx;
    if (cb != NULL) {
        cb(ready, ctx);
    }
}

esp_err_t core_net_service_init(const core_net_port_t *port,
                                core_net_network_cb_t network_cb,
                                void *network_cb_ctx, bool configured)
{
    if (port == NULL || port->set_credentials == NULL
        || port->clear_credentials == NULL || port->connect == NULL
        || port->schedule_retry == NULL || port->cancel_retry == NULL
        || port->lock == NULL || port->unlock == NULL
        || port->http_get == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (s_net.initialized) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    memset(&s_net, 0, sizeof s_net);
    s_net.port = *port;
    s_net.network_cb = network_cb;
    s_net.network_cb_ctx = network_cb_ctx;
    s_net.configured = configured;
    s_net.state = configured ? CORE_NET_WIFI_DISCONNECTED
                             : CORE_NET_WIFI_UNCONFIGURED;
    s_net.initialized = true;
    return ESP_OK;
}

void core_net_service_shutdown(void)
{
    if (s_net.initialized) {
        s_net.port.lock(s_net.port.ctx);
        s_net.initialized = false;
        s_net.port.unlock(s_net.port.ctx);
    }
    memset(&s_net, 0, sizeof s_net);
}

static esp_err_t start_connect(void)
{
    s_net.port.lock(s_net.port.ctx);
    if (!s_net.initialized) {
        s_net.port.unlock(s_net.port.ctx);
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (!s_net.configured) {
        s_net.state = CORE_NET_WIFI_UNCONFIGURED;
        s_net.port.unlock(s_net.port.ctx);
        return ESP_OK;
    }
    bool was_ready = s_net.ip_ready;
    s_net.ip_ready = false;
    s_net.ip_address[0] = '\0';
    s_net.rssi = 0;
    s_net.state = CORE_NET_WIFI_CONNECTING;
    s_net.port.unlock(s_net.port.ctx);
    s_net.port.cancel_retry(s_net.port.ctx);
    esp_err_t error = s_net.port.connect(s_net.port.ctx);
    if (error != ESP_OK) {
        s_net.port.lock(s_net.port.ctx);
        s_net.state = CORE_NET_WIFI_FAILED;
        uint32_t delay = next_backoff_locked();
        s_net.port.unlock(s_net.port.ctx);
        s_net.port.schedule_retry(s_net.port.ctx, delay);
    }
    if (notify_ready_change(was_ready, false)) {
        call_network_cb(false);
    }
    return error;
}

esp_err_t core_net_service_start(void)
{
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    return start_connect();
}

esp_err_t core_net_set_credentials(const char *ssid, const char *password)
{
    esp_err_t error = net_validate_credentials(ssid, password);
    if (error != ESP_OK) {
        return error;
    }
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    error = s_net.port.set_credentials(s_net.port.ctx, ssid, password);
    if (error != ESP_OK) {
        return error;
    }
    s_net.port.lock(s_net.port.ctx);
    bool was_ready = s_net.ip_ready;
    s_net.configured = true;
    s_net.ip_ready = false;
    s_net.ip_address[0] = '\0';
    s_net.rssi = 0;
    s_net.backoff_step = 0;
    s_net.state = CORE_NET_WIFI_CONNECTING;
    s_net.port.unlock(s_net.port.ctx);
    if (notify_ready_change(was_ready, false)) {
        call_network_cb(false);
    }
    s_net.port.cancel_retry(s_net.port.ctx);
    error = s_net.port.connect(s_net.port.ctx);
    if (error != ESP_OK) {
        s_net.port.lock(s_net.port.ctx);
        s_net.state = CORE_NET_WIFI_FAILED;
        uint32_t delay = next_backoff_locked();
        s_net.port.unlock(s_net.port.ctx);
        s_net.port.schedule_retry(s_net.port.ctx, delay);
    }
    return ESP_OK;
}

esp_err_t core_net_clear_credentials(void)
{
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    esp_err_t error = s_net.port.clear_credentials(s_net.port.ctx);
    if (error != ESP_OK) {
        return error;
    }
    s_net.port.lock(s_net.port.ctx);
    bool was_ready = s_net.ip_ready;
    s_net.configured = false;
    s_net.ip_ready = false;
    s_net.ip_address[0] = '\0';
    s_net.rssi = 0;
    s_net.backoff_step = 0;
    s_net.state = CORE_NET_WIFI_UNCONFIGURED;
    s_net.port.unlock(s_net.port.ctx);
    s_net.port.cancel_retry(s_net.port.ctx);
    if (notify_ready_change(was_ready, false)) {
        call_network_cb(false);
    }
    return ESP_OK;
}

esp_err_t core_net_service_on_event(core_net_wifi_event_t event,
                                    const char *ip_address, int8_t rssi)
{
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (event == CORE_NET_EVENT_GOT_IP) {
        if (ip_address == NULL) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        size_t length = strnlen(ip_address, 16);
        if (length == 0 || length > CORE_NET_IP_MAX) {
            return ESP_ERR_NOMI_VALIDATION;
        }
    }
    if (event != CORE_NET_EVENT_CONNECTING
        && event != CORE_NET_EVENT_CONNECTED
        && event != CORE_NET_EVENT_GOT_IP
        && event != CORE_NET_EVENT_DISCONNECTED
        && event != CORE_NET_EVENT_FAILED) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    bool was_ready;
    bool now_ready;
    uint32_t retry_delay = 0;
    s_net.port.lock(s_net.port.ctx);
    was_ready = s_net.ip_ready;
    if (!s_net.configured) {
        /* Ignore queued/stale WiFi events after credentials were cleared. */
        s_net.state = CORE_NET_WIFI_UNCONFIGURED;
        s_net.ip_ready = false;
        s_net.ip_address[0] = '\0';
        s_net.rssi = 0;
        s_net.port.unlock(s_net.port.ctx);
        return ESP_OK;
    }
    switch (event) {
    case CORE_NET_EVENT_CONNECTING:
        s_net.state = CORE_NET_WIFI_CONNECTING;
        s_net.ip_ready = false;
        s_net.ip_address[0] = '\0';
        break;
    case CORE_NET_EVENT_CONNECTED:
        s_net.state = CORE_NET_WIFI_CONNECTED;
        s_net.rssi = rssi;
        s_net.ip_ready = false;
        s_net.ip_address[0] = '\0';
        break;
    case CORE_NET_EVENT_GOT_IP:
        s_net.state = CORE_NET_WIFI_GOT_IP;
        s_net.ip_ready = true;
        (void)snprintf(s_net.ip_address, sizeof s_net.ip_address, "%s",
                       ip_address);
        s_net.rssi = rssi;
        s_net.backoff_step = 0;
        break;
    case CORE_NET_EVENT_DISCONNECTED:
        s_net.state = CORE_NET_WIFI_DISCONNECTED;
        s_net.ip_ready = false;
        s_net.ip_address[0] = '\0';
        s_net.rssi = 0;
        if (s_net.configured) {
            retry_delay = next_backoff_locked();
        }
        break;
    case CORE_NET_EVENT_FAILED:
        s_net.state = CORE_NET_WIFI_FAILED;
        s_net.ip_ready = false;
        s_net.ip_address[0] = '\0';
        s_net.rssi = 0;
        if (s_net.configured) {
            retry_delay = next_backoff_locked();
        }
        break;
    default:
        s_net.port.unlock(s_net.port.ctx);
        return ESP_ERR_NOMI_VALIDATION;
    }
    now_ready = s_net.ip_ready;
    s_net.port.unlock(s_net.port.ctx);
    if (retry_delay != 0) {
        s_net.port.schedule_retry(s_net.port.ctx, retry_delay);
    }
    if (event == CORE_NET_EVENT_GOT_IP) {
        s_net.port.cancel_retry(s_net.port.ctx);
    }
    if (notify_ready_change(was_ready, now_ready)) {
        call_network_cb(now_ready);
    }
    return ESP_OK;
}

void core_net_service_on_retry_timer(void)
{
    if (!s_net.initialized) {
        return;
    }
    s_net.port.lock(s_net.port.ctx);
    bool should_connect = s_net.configured && !s_net.ip_ready;
    if (should_connect) {
        s_net.state = CORE_NET_WIFI_CONNECTING;
    }
    s_net.port.unlock(s_net.port.ctx);
    if (!should_connect) {
        return;
    }
    esp_err_t error = s_net.port.connect(s_net.port.ctx);
    if (error != ESP_OK) {
        s_net.port.lock(s_net.port.ctx);
        s_net.state = CORE_NET_WIFI_FAILED;
        uint32_t delay = next_backoff_locked();
        s_net.port.unlock(s_net.port.ctx);
        s_net.port.schedule_retry(s_net.port.ctx, delay);
    }
}

esp_err_t core_net_get_status(core_net_status_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_net.port.lock(s_net.port.ctx);
    out->state = s_net.state;
    out->configured = s_net.configured;
    out->ip_ready = s_net.ip_ready;
    out->rssi = s_net.rssi;
    (void)snprintf(out->ip_address, sizeof out->ip_address, "%s",
                   s_net.ip_address);
    s_net.port.unlock(s_net.port.ctx);
    return ESP_OK;
}

esp_err_t core_net_service_http_get(core_net_http_get_t *io)
{
    if (io == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    io->response_len = 0;
    io->http_status = 0;
    if (!s_net.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_net.port.lock(s_net.port.ctx);
    bool ready = s_net.ip_ready && s_net.state == CORE_NET_WIFI_GOT_IP;
    core_net_port_t port = s_net.port;
    s_net.port.unlock(s_net.port.ctx);
    if (!ready) {
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    return port.http_get(port.ctx, io);
}
