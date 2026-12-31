#ifndef NOMI_TIME_LUNAR_H
#define NOMI_TIME_LUNAR_H

#include "nomi/time.h"

esp_err_t core_time_lunar_convert(const core_time_local_t *local,
                                  core_lunar_t *out);

#endif
