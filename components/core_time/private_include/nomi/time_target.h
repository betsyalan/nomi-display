#ifndef NOMI_TIME_TARGET_H
#define NOMI_TIME_TARGET_H

#include <stdbool.h>

#include "nomi/errors.h"

esp_err_t core_time_target_start(void);
void core_time_target_set_network_ready(bool ready);

#endif
