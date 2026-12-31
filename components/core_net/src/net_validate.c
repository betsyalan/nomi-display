#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nomi/net_internal.h"

static bool is_hex_digit(char ch)
{
    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')
           || (ch >= 'A' && ch <= 'F');
}

static bool is_visible_ascii(char ch)
{
    return (unsigned char)ch >= 0x21u && (unsigned char)ch <= 0x7Eu;
}

static bool url_has_valid_host(const char *url, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        unsigned char ch = (unsigned char)url[i];
        if (ch <= 0x20u || ch == 0x7Fu) {
            return false;
        }
    }
    size_t authority_start = 8u;
    size_t authority_end = authority_start;
    while (authority_end < len && url[authority_end] != '/'
           && url[authority_end] != '?' && url[authority_end] != '#') {
        authority_end += 1u;
    }
    if (authority_end == authority_start) {
        return false;
    }
    size_t host_start = authority_start;
    for (size_t i = authority_start; i < authority_end; ++i) {
        if (url[i] == '@') {
            host_start = i + 1u;
        }
    }
    if (host_start >= authority_end) {
        return false;
    }
    if (url[host_start] == '[') {
        size_t closing = host_start + 1u;
        while (closing < authority_end && url[closing] != ']') {
            closing += 1u;
        }
        if (closing >= authority_end || closing == host_start + 1u) {
            return false;
        }
        if (closing + 1u < authority_end && url[closing + 1u] != ':') {
            return false;
        }
        return true;
    }
    size_t host_end = host_start;
    while (host_end < authority_end && url[host_end] != ':') {
        host_end += 1u;
    }
    return host_end > host_start;
}

esp_err_t net_validate_credentials(const char *ssid, const char *password)
{
    if (ssid == NULL || password == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t ssid_len = strnlen(ssid, CORE_NET_SSID_MAX + 1u);
    if (ssid_len == 0 || ssid_len > CORE_NET_SSID_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t password_len = strnlen(password, CORE_NET_PASSWORD_HEX + 1u);
    if (password_len == CORE_NET_PASSWORD_HEX) {
        for (size_t i = 0; i < password_len; ++i) {
            if (!is_hex_digit(password[i])) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
        return ESP_OK;
    }
    if (password_len < CORE_NET_PASSWORD_MIN
        || password_len > CORE_NET_PASSWORD_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    for (size_t i = 0; i < password_len; ++i) {
        if (!is_visible_ascii(password[i])) {
            return ESP_ERR_NOMI_VALIDATION;
        }
    }
    return ESP_OK;
}

esp_err_t net_validate_http_get(const core_net_http_get_t *io)
{
    if (io == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (io->url == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t url_len = strnlen(io->url, CORE_NET_URL_MAX + 1u);
    if (url_len <= 8u || url_len > CORE_NET_URL_MAX
        || strncmp(io->url, "https://", 8) != 0
        || !url_has_valid_host(io->url, url_len)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (io->response_buf == NULL || io->response_cap == 0
        || io->response_cap > CORE_NET_RESPONSE_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (io->timeout_ms != 0
        && (io->timeout_ms < CORE_NET_TIMEOUT_MIN_MS
            || io->timeout_ms > CORE_NET_TIMEOUT_MAX_MS)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (io->accept != NULL) {
        size_t accept_len = strnlen(io->accept, CORE_NET_ACCEPT_MAX + 1u);
        if (accept_len > CORE_NET_ACCEPT_MAX) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t i = 0; i < accept_len; ++i) {
            unsigned char ch = (unsigned char)io->accept[i];
            if (ch < 0x20u || ch > 0x7Eu) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    return ESP_OK;
}

uint32_t net_http_timeout_ms(uint32_t requested_ms)
{
    return requested_ms == 0 ? CORE_NET_TIMEOUT_DEFAULT_MS : requested_ms;
}
