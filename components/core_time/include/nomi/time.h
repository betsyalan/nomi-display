#ifndef NOMI_TIME_H
#define NOMI_TIME_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef struct {
    int16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint8_t weekday;
    int32_t utc_offset_sec;
    bool valid;
    bool synced;
} core_time_local_t;

typedef struct {
    int16_t year;
    uint8_t month;
    uint8_t day;
    bool leap_month;
    char year_ganzhi[16];
    char month_ganzhi[16];
    char day_ganzhi[16];
    char zodiac[8];
} core_lunar_t;

typedef enum {
    CORE_TIME_SYNC_NONE = 0,
    CORE_TIME_SYNC_OK,
    CORE_TIME_SYNC_FAILED,
} core_time_sync_state_t;

typedef struct {
    bool time_valid;
    bool synced;
    core_time_sync_state_t last_sync_state;
    int64_t last_sync_epoch;
    int64_t last_sync_attempt_epoch;
    esp_err_t last_error;
} core_time_status_t;

esp_err_t core_time_get_local(core_time_local_t *out);
esp_err_t core_time_get_status(core_time_status_t *out);
esp_err_t core_time_get_lunar(const core_time_local_t *local, core_lunar_t *out);
esp_err_t core_time_request_sync(void);

#endif
