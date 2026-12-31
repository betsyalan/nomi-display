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

esp_err_t net_validate_credentials(const char *ssid, const char *password);
esp_err_t net_validate_http_get(const core_net_http_get_t *io);
uint32_t net_http_timeout_ms(uint32_t requested_ms);

#endif
