#include "nomi/net_internal.h"

esp_err_t core_net_http_get(core_net_http_get_t *io)
{
    if (io != NULL) {
        io->response_len = 0;
        io->http_status = 0;
    }
    esp_err_t error = net_validate_http_get(io);
    if (error != ESP_OK) {
        return error;
    }
    return core_net_service_http_get(io);
}
