#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/time_lunar.h"
#include "test_support.h"

static int check_lunar(int16_t year, uint8_t month, uint8_t day,
                       int16_t lunar_year, uint8_t lunar_month, uint8_t lunar_day,
                       bool leap, const char *year_ganzhi,
                       const char *month_ganzhi, const char *day_ganzhi,
                       const char *zodiac)
{
    core_time_local_t local = {
        .year = year,
        .month = month,
        .day = day,
        .valid = true,
    };
    core_lunar_t out = {0};
    TEST_ASSERT(core_time_lunar_convert(&local, &out) == ESP_OK);
    TEST_ASSERT(out.year == lunar_year);
    TEST_ASSERT(out.month == lunar_month);
    TEST_ASSERT(out.day == lunar_day);
    TEST_ASSERT(out.leap_month == leap);
    TEST_ASSERT(strcmp(out.year_ganzhi, year_ganzhi) == 0);
    TEST_ASSERT(strcmp(out.month_ganzhi, month_ganzhi) == 0);
    TEST_ASSERT(strcmp(out.day_ganzhi, day_ganzhi) == 0);
    TEST_ASSERT(strcmp(out.zodiac, zodiac) == 0);
    return 0;
}

static int test_known_dates(void)
{
    TEST_ASSERT(check_lunar(1900, 1, 1, 1899, 12, 1, false,
                            "己亥", "丁丑", "甲戌", "猪") == 0);
    TEST_ASSERT(check_lunar(1900, 1, 31, 1900, 1, 1, false,
                            "庚子", "戊寅", "甲辰", "鼠") == 0);
    TEST_ASSERT(check_lunar(2000, 2, 5, 2000, 1, 1, false,
                            "庚辰", "戊寅", "癸巳", "龙") == 0);
    TEST_ASSERT(check_lunar(2023, 3, 22, 2023, 2, 1, true,
                            "癸卯", "乙卯", "己卯", "兔") == 0);
    TEST_ASSERT(check_lunar(2024, 2, 10, 2024, 1, 1, false,
                            "甲辰", "丙寅", "甲辰", "龙") == 0);
    TEST_ASSERT(check_lunar(2025, 1, 29, 2025, 1, 1, false,
                            "乙巳", "戊寅", "戊戌", "蛇") == 0);
    TEST_ASSERT(check_lunar(2026, 2, 17, 2026, 1, 1, false,
                            "丙午", "庚寅", "壬戌", "马") == 0);
    TEST_ASSERT(check_lunar(2100, 12, 31, 2100, 12, 1, false,
                            "庚申", "己丑", "丁未", "猴") == 0);
    return 0;
}

static int test_errors_and_boundaries(void)
{
    core_time_local_t local = {.year = 2024, .month = 2, .day = 10, .valid = true};
    core_lunar_t out = {0};
    TEST_ASSERT(core_time_lunar_convert(NULL, &out) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_time_lunar_convert(&local, NULL) == ESP_ERR_NOMI_VALIDATION);
    local.valid = false;
    TEST_ASSERT(core_time_lunar_convert(&local, &out) == ESP_ERR_NOMI_NOT_READY);
    local.valid = true;
    local.year = 1899;
    TEST_ASSERT(core_time_lunar_convert(&local, &out) == ESP_ERR_NOMI_UNSUPPORTED);
    local.year = 2101;
    TEST_ASSERT(core_time_lunar_convert(&local, &out) == ESP_ERR_NOMI_UNSUPPORTED);
    local.year = 1900;
    local.month = 2;
    local.day = 30;
    TEST_ASSERT(core_time_lunar_convert(&local, &out) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_known_dates", test_known_dates},
        {"test_errors_and_boundaries", test_errors_and_boundaries},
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
    printf("OK: test_core_time_lunar\n");
    return 0;
}
