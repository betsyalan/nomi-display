#ifndef NOMI_HOST_ESP_LOG_H
#define NOMI_HOST_ESP_LOG_H

#include "esp_err.h"

#define ESP_LOGE(tag, ...) ((void)(tag))

const char *esp_err_to_name(esp_err_t err);

#endif
