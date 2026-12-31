#include <stdbool.h>
#include <stdint.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "nomi/net_internal.h"

static esp_err_t map_http_error(esp_err_t error)
{
    if (error == ESP_ERR_HTTP_CONNECTING || error == ESP_ERR_HTTP_EAGAIN
        || error == ESP_ERR_TIMEOUT) {
        return ESP_ERR_NOMI_TIMEOUT;
    }
    return ESP_ERR_NOMI_UNAVAILABLE;
}

esp_err_t core_net_http_target_get(void *ctx, core_net_http_get_t *io)
{
    (void)ctx;
    esp_http_client_config_t config = {
        .url = io->url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = (int)net_http_timeout_ms(io->timeout_ms),
        .disable_auto_redirect = true,
        .max_redirection_count = 0,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t error = ESP_OK;
    if (io->accept != NULL && io->accept[0] != '\0') {
        error = esp_http_client_set_header(client, "Accept", io->accept);
        if (error != ESP_OK) {
            esp_http_client_cleanup(client);
            return ESP_ERR_NOMI_UNAVAILABLE;
        }
    }
    error = esp_http_client_open(client, 0);
    if (error != ESP_OK) {
        esp_http_client_cleanup(client);
        return map_http_error(error);
    }
    int64_t content_length = esp_http_client_fetch_headers(client);
    if (content_length < 0) {
        error = map_http_error((esp_err_t)(-content_length));
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return error;
    }
    if (content_length > (int64_t)io->response_cap) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    int status = esp_http_client_get_status_code(client);
    size_t total = 0;
    while (true) {
        if (total == io->response_cap) {
            char extra = 0;
            int read = esp_http_client_read(client, &extra, 1);
            if (read > 0) {
                esp_http_client_close(client);
                esp_http_client_cleanup(client);
                return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
            }
            if (read < 0) {
                error = map_http_error((esp_err_t)(-read));
                esp_http_client_close(client);
                esp_http_client_cleanup(client);
                return error;
            }
            break;
        }
        int read = esp_http_client_read(client,
                                        (char *)io->response_buf + total,
                                        (int)(io->response_cap - total));
        if (read < 0) {
            error = map_http_error((esp_err_t)(-read));
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            return error;
        }
        if (read == 0) {
            break;
        }
        total += (size_t)read;
    }
    if (!esp_http_client_is_complete_data_received(client)) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    io->response_len = total;
    io->http_status = status;
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ESP_OK;
}
