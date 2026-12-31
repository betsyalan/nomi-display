#ifndef NOMI_NET_TARGET_H
#define NOMI_NET_TARGET_H

#include <stdbool.h>

#include "nomi/errors.h"

typedef void (*core_net_target_network_cb_t)(bool ready, void *ctx);

esp_err_t core_net_target_start(core_net_target_network_cb_t cb, void *ctx);
esp_err_t core_net_target_set_credentials(const char *ssid,
                                          const char *password);
esp_err_t core_net_target_clear_credentials(void);

#endif
