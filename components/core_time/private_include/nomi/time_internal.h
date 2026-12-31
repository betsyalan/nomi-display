#ifndef NOMI_TIME_INTERNAL_H
#define NOMI_TIME_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"
#include "nomi/time.h"

#define CORE_TIME_TZ_DEFAULT "Asia/Shanghai"
#define CORE_TIME_TZ_UTC "UTC"
#define CORE_TIME_SYNC_THROTTLE_MS 60000u
#define CORE_TIME_VALID_EPOCH_MIN 1577836800LL /* 2020-01-01T00:00:00Z */

typedef struct {
    void *ctx;
    esp_err_t (*request_sync)(void *ctx);
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    uint64_t (*now_ms)(void *ctx);
} core_time_port_t;

void core_time_calc_from_epoch(int64_t epoch_sec, int32_t offset_sec,
                               core_time_local_t *out);
bool core_time_tz_lookup(const char *timezone, int32_t *offset_sec,
                         const char **posix_tz);

esp_err_t core_time_service_init(const core_time_port_t *port);
void core_time_service_shutdown(void);
void core_time_service_set_timezone(const char *timezone);
void core_time_service_set_initial_epoch(int64_t epoch, bool valid);
void core_time_service_on_sync_result(bool success, int64_t epoch,
                                      esp_err_t error);

#endif
