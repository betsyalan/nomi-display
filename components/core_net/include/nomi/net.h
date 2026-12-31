#ifndef NOMI_NET_H
#define NOMI_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef enum {
    CORE_NET_WIFI_UNCONFIGURED = 0,
    CORE_NET_WIFI_DISCONNECTED,
    CORE_NET_WIFI_CONNECTING,
    CORE_NET_WIFI_CONNECTED,
    CORE_NET_WIFI_GOT_IP,
    CORE_NET_WIFI_FAILED,
} core_net_wifi_state_t;

typedef struct {
    core_net_wifi_state_t state;
    bool configured;
    bool ip_ready;
    char ip_address[16];
    int8_t rssi;
} core_net_status_t;

typedef struct {
    const char *url;
    const char *accept;
    uint32_t timeout_ms;
    uint8_t *response_buf;
    size_t response_cap;
    size_t response_len;
    int http_status;
} core_net_http_get_t;

esp_err_t core_net_get_status(core_net_status_t *out);
esp_err_t core_net_http_get(core_net_http_get_t *io);

#endif
