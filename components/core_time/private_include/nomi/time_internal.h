#ifndef NOMI_TIME_INTERNAL_H
#define NOMI_TIME_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/time.h"

#define CORE_TIME_TZ_DEFAULT "Asia/Shanghai"
#define CORE_TIME_TZ_UTC "UTC"

void core_time_calc_from_epoch(int64_t epoch_sec, int32_t offset_sec,
                               core_time_local_t *out);
bool core_time_tz_lookup(const char *timezone, int32_t *offset_sec,
                         const char **posix_tz);

#endif
