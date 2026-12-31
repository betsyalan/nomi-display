#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/time_internal.h"
#include "test_support.h"

static int check_local(int64_t epoch, int32_t offset, int16_t year, uint8_t month,
                       uint8_t day, uint8_t hour, uint8_t minute, uint8_t second,
                       uint8_t weekday)
{
    core_time_local_t local = {0};
    core_time_calc_from_epoch(epoch, offset, &local);
    TEST_ASSERT(local.year == year);
    TEST_ASSERT(local.month == month);
    TEST_ASSERT(local.day == day);
    TEST_ASSERT(local.hour == hour);
    TEST_ASSERT(local.minute == minute);
    TEST_ASSERT(local.second == second);
    TEST_ASSERT(local.weekday == weekday);
    TEST_ASSERT(local.utc_offset_sec == offset);
    return 0;
}

static int test_utc_conversion(void)
{
    TEST_ASSERT(check_local(0, 0, 1970, 1, 1, 0, 0, 0, 4) == 0);
    TEST_ASSERT(check_local(1707523200, 0, 2024, 2, 10, 0, 0, 0, 6) == 0);
    TEST_ASSERT(check_local(1707523200, 28800, 2024, 2, 10, 8, 0, 0, 6) == 0);
    TEST_ASSERT(check_local(1707595200, 28800, 2024, 2, 11, 4, 0, 0, 0) == 0);
    TEST_ASSERT(check_local(1709251199, 0, 2024, 2, 29, 23, 59, 59, 4) == 0);
    TEST_ASSERT(check_local(-2208988800LL, 0, 1900, 1, 1, 0, 0, 0, 1) == 0);
    TEST_ASSERT(check_local(4133980799LL, 0, 2100, 12, 31, 23, 59, 59, 5) == 0);
    return 0;
}

static int test_timezone_lookup(void)
{
    int32_t offset = -1;
    const char *posix = NULL;
    TEST_ASSERT(core_time_tz_lookup("Asia/Shanghai", &offset, &posix));
    TEST_ASSERT(offset == 28800);
    TEST_ASSERT(posix != NULL && strcmp(posix, "CST-8") == 0);
    TEST_ASSERT(core_time_tz_lookup("UTC", &offset, &posix));
    TEST_ASSERT(offset == 0);
    TEST_ASSERT(posix != NULL && strcmp(posix, "UTC0") == 0);
    TEST_ASSERT(!core_time_tz_lookup("Mars/Olympus", &offset, &posix));
    TEST_ASSERT(!core_time_tz_lookup(NULL, &offset, &posix));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_utc_conversion", test_utc_conversion},
        {"test_timezone_lookup", test_timezone_lookup},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_time_calc\n");
    return 0;
}
