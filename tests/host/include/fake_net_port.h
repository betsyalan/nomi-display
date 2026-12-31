#ifndef FAKE_NET_PORT_H
#define FAKE_NET_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/net_internal.h"

typedef struct {
    core_net_port_t port;
    int set_calls;
    int clear_calls;
    int connect_calls;
    int cancel_retry_calls;
    int schedule_retry_calls;
    esp_err_t set_result;
    esp_err_t clear_result;
    esp_err_t connect_result;
    esp_err_t http_result;
    int http_calls;
    int http_status;
    const char *http_body;
    size_t http_body_len;
    bool http_overflow;
    bool http_called_under_lock;
    char last_url[513];
    char last_accept[65];
    uint32_t last_timeout_ms;
    bool last_accept_null;
    uint32_t last_retry_delay_ms;
    int lock_depth;
    int lock_calls;
    int unlock_calls;
    bool set_called_under_lock;
    bool connect_called_under_lock;
    bool clear_called_under_lock;
    char last_ssid[64];
    char last_password[80];
} fake_net_port_t;

void fake_net_port_init(fake_net_port_t *fake);

#endif
