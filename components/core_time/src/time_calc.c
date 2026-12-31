#include <stddef.h>
#include <string.h>

#include "nomi/time_internal.h"

static int64_t floor_div(int64_t value, int64_t divisor)
{
    int64_t quotient = value / divisor;
    int64_t remainder = value % divisor;
    if (remainder < 0) {
        quotient -= 1;
    }
    return quotient;
}

static void civil_from_days(int64_t days, int16_t *year, uint8_t *month,
                            uint8_t *day)
{
    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp + (mp < 10 ? 3 : (unsigned)-9);
    *year = (int16_t)(y + (m <= 2));
    *month = (uint8_t)m;
    *day = (uint8_t)d;
}

void core_time_calc_from_epoch(int64_t epoch_sec, int32_t offset_sec,
                               core_time_local_t *out)
{
    if (out == NULL) {
        return;
    }
    int64_t local_sec = epoch_sec + offset_sec;
    int64_t days = floor_div(local_sec, 86400);
    int64_t second_of_day = local_sec - days * 86400;
    civil_from_days(days, &out->year, &out->month, &out->day);
    out->hour = (uint8_t)(second_of_day / 3600);
    out->minute = (uint8_t)((second_of_day % 3600) / 60);
    out->second = (uint8_t)(second_of_day % 60);
    int64_t weekday = (days + 4) % 7;
    if (weekday < 0) {
        weekday += 7;
    }
    out->weekday = (uint8_t)weekday;
    out->utc_offset_sec = offset_sec;
}

bool core_time_tz_lookup(const char *timezone, int32_t *offset_sec,
                         const char **posix_tz)
{
    if (timezone == NULL) {
        return false;
    }
    if (strcmp(timezone, CORE_TIME_TZ_DEFAULT) == 0) {
        if (offset_sec != NULL) {
            *offset_sec = 28800;
        }
        if (posix_tz != NULL) {
            *posix_tz = "CST-8";
        }
        return true;
    }
    if (strcmp(timezone, CORE_TIME_TZ_UTC) == 0) {
        if (offset_sec != NULL) {
            *offset_sec = 0;
        }
        if (posix_tz != NULL) {
            *posix_tz = "UTC0";
        }
        return true;
    }
    return false;
}
