#ifndef NOMI_NET_INTERNAL_H
#define NOMI_NET_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/net.h"

#define CORE_NET_SSID_MAX 32u
#define CORE_NET_PASSWORD_MIN 8u
#define CORE_NET_PASSWORD_MAX 63u
#define CORE_NET_PASSWORD_HEX 64u
#define CORE_NET_URL_MAX 512u
#define CORE_NET_RESPONSE_MAX 65536u
#define CORE_NET_TIMEOUT_DEFAULT_MS 5000u
#define CORE_NET_TIMEOUT_MIN_MS 1000u
#define CORE_NET_TIMEOUT_MAX_MS 15000u
#define CORE_NET_ACCEPT_MAX 64u

typedef enum {
    CORE_NET_EVENT_CONNECTING = 0,
    CORE_NET_EVENT_CONNECTED,
    CORE_NET_EVENT_GOT_IP,
    CORE_NET_EVENT_DISCONNECTED,
    CORE_NET_EVENT_FAILED,
} core_net_wifi_event_t;

typedef void (*core_net_network_cb_t)(bool network_ready, void *ctx);

typedef struct {
    void *ctx;
    esp_err_t (*set_credentials)(void *ctx, const char *ssid,
                                 const char *password);
    esp_err_t (*clear_credentials)(void *ctx);
    esp_err_t (*connect)(void *ctx);
    void (*schedule_retry)(void *ctx, uint32_t delay_ms);
    void (*cancel_retry)(void *ctx);
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    esp_err_t (*http_get)(void *ctx, core_net_http_get_t *io);
} core_net_port_t;

esp_err_t net_validate_credentials(const char *ssid, const char *password);
esp_err_t net_validate_http_get(const core_net_http_get_t *io);
uint32_t net_http_timeout_ms(uint32_t requested_ms);

esp_err_t core_net_service_init(const core_net_port_t *port,
                                core_net_network_cb_t network_cb,
                                void *network_cb_ctx, bool configured);
void core_net_service_shutdown(void);
esp_err_t core_net_service_start(void);
esp_err_t core_net_set_credentials(const char *ssid, const char *password);
esp_err_t core_net_clear_credentials(void);
esp_err_t core_net_service_on_event(core_net_wifi_event_t event,
                                    const char *ip_address, int8_t rssi);
void core_net_service_on_retry_timer(void);
esp_err_t core_net_service_http_get(core_net_http_get_t *io);

#endif
