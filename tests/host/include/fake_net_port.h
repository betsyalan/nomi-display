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
