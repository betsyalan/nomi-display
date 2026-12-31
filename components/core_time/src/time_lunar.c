#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/time_lunar.h"

/*
 * The table is generated offline from sxtwl (Chinese calendar/astronomy
 * library) for lunar years 1899..2100 and verified against the dates in
 * tests/host/test_core_time_lunar.c. It is static runtime data only; no
 * runtime dependency on sxtwl, network, or files is used.
 *
 * info layout: bits 0..12 are sequential lunar month lengths (1 = 30 days,
 * 0 = 29 days, including the leap month slot when present); bits 13..16
 * hold the leap month number (0 = no leap month).
 */
typedef struct {
    int32_t new_year_day; /* days since 1970-01-01 for lunar month 1 day 1 */
    uint32_t info;
} core_lunar_year_t;

#define CORE_LUNAR_FIRST_YEAR 1899
#define CORE_LUNAR_LAST_YEAR 2100

static const core_lunar_year_t s_years[] = {
    {.new_year_day = -25892, .info = 0x00AD5u}, /* 1899 */
    {.new_year_day = -25537, .info = 0x116D2u}, /* 1900 */
    {.new_year_day = -25153, .info = 0x00752u}, /* 1901 */
    {.new_year_day = -24799, .info = 0x00EA5u}, /* 1902 */
    {.new_year_day = -24444, .info = 0x0B64Au}, /* 1903 */
    {.new_year_day = -24061, .info = 0x0064Bu}, /* 1904 */
    {.new_year_day = -23707, .info = 0x00A9Bu}, /* 1905 */
    {.new_year_day = -23352, .info = 0x09556u}, /* 1906 */
    {.new_year_day = -22968, .info = 0x0056Au}, /* 1907 */
    {.new_year_day = -22614, .info = 0x00B59u}, /* 1908 */
    {.new_year_day = -22259, .info = 0x05752u}, /* 1909 */
    {.new_year_day = -21875, .info = 0x00752u}, /* 1910 */
    {.new_year_day = -21521, .info = 0x0DB25u}, /* 1911 */
    {.new_year_day = -21137, .info = 0x00B25u}, /* 1912 */
    {.new_year_day = -20783, .info = 0x00A4Bu}, /* 1913 */
    {.new_year_day = -20429, .info = 0x0B4ABu}, /* 1914 */
    {.new_year_day = -20045, .info = 0x002ADu}, /* 1915 */
    {.new_year_day = -19691, .info = 0x0056Bu}, /* 1916 */
    {.new_year_day = -19336, .info = 0x04B69u}, /* 1917 */
    {.new_year_day = -18952, .info = 0x00DA9u}, /* 1918 */
    {.new_year_day = -18597, .info = 0x0FD92u}, /* 1919 */
    {.new_year_day = -18213, .info = 0x00E92u}, /* 1920 */
    {.new_year_day = -17859, .info = 0x00D25u}, /* 1921 */
    {.new_year_day = -17505, .info = 0x0BA4Du}, /* 1922 */
    {.new_year_day = -17121, .info = 0x00A56u}, /* 1923 */
    {.new_year_day = -16767, .info = 0x002B6u}, /* 1924 */
    {.new_year_day = -16413, .info = 0x095B5u}, /* 1925 */
    {.new_year_day = -16028, .info = 0x006D4u}, /* 1926 */
    {.new_year_day = -15674, .info = 0x00EA9u}, /* 1927 */
    {.new_year_day = -15319, .info = 0x05E92u}, /* 1928 */
    {.new_year_day = -14935, .info = 0x00E92u}, /* 1929 */
    {.new_year_day = -14581, .info = 0x0CD26u}, /* 1930 */
    {.new_year_day = -14198, .info = 0x0052Bu}, /* 1931 */
    {.new_year_day = -13844, .info = 0x00A57u}, /* 1932 */
    {.new_year_day = -13489, .info = 0x0B2B6u}, /* 1933 */
    {.new_year_day = -13105, .info = 0x00B5Au}, /* 1934 */
    {.new_year_day = -12750, .info = 0x006D4u}, /* 1935 */
    {.new_year_day = -12396, .info = 0x06EC9u}, /* 1936 */
    {.new_year_day = -12012, .info = 0x00749u}, /* 1937 */
    {.new_year_day = -11658, .info = 0x0F693u}, /* 1938 */
    {.new_year_day = -11274, .info = 0x00A93u}, /* 1939 */
    {.new_year_day = -10920, .info = 0x0052Bu}, /* 1940 */
    {.new_year_day = -10566, .info = 0x0CA5Bu}, /* 1941 */
    {.new_year_day = -10182, .info = 0x00AADu}, /* 1942 */
    {.new_year_day = -9827, .info = 0x0056Au}, /* 1943 */
    {.new_year_day = -9473, .info = 0x09B55u}, /* 1944 */
    {.new_year_day = -9088, .info = 0x00BA4u}, /* 1945 */
    {.new_year_day = -8734, .info = 0x00B49u}, /* 1946 */
    {.new_year_day = -8380, .info = 0x05A93u}, /* 1947 */
    {.new_year_day = -7996, .info = 0x00A95u}, /* 1948 */
    {.new_year_day = -7642, .info = 0x0F52Du}, /* 1949 */
    {.new_year_day = -7258, .info = 0x00536u}, /* 1950 */
    {.new_year_day = -6904, .info = 0x00AADu}, /* 1951 */
    {.new_year_day = -6549, .info = 0x0B5AAu}, /* 1952 */
    {.new_year_day = -6165, .info = 0x005B2u}, /* 1953 */
    {.new_year_day = -5811, .info = 0x00DA5u}, /* 1954 */
    {.new_year_day = -5456, .info = 0x07D4Au}, /* 1955 */
    {.new_year_day = -5072, .info = 0x00D4Au}, /* 1956 */
    {.new_year_day = -4718, .info = 0x10A95u}, /* 1957 */
    {.new_year_day = -4335, .info = 0x00A97u}, /* 1958 */
    {.new_year_day = -3980, .info = 0x00556u}, /* 1959 */
    {.new_year_day = -3626, .info = 0x0CAB5u}, /* 1960 */
    {.new_year_day = -3242, .info = 0x00AD5u}, /* 1961 */
    {.new_year_day = -2887, .info = 0x006D2u}, /* 1962 */
    {.new_year_day = -2533, .info = 0x08EA5u}, /* 1963 */
    {.new_year_day = -2149, .info = 0x00EA5u}, /* 1964 */
    {.new_year_day = -1794, .info = 0x0064Au}, /* 1965 */
    {.new_year_day = -1441, .info = 0x06C97u}, /* 1966 */
    {.new_year_day = -1057, .info = 0x00A9Bu}, /* 1967 */
    {.new_year_day = -702, .info = 0x0F55Au}, /* 1968 */
    {.new_year_day = -318, .info = 0x0056Au}, /* 1969 */
    {.new_year_day = 36, .info = 0x00B69u}, /* 1970 */
    {.new_year_day = 391, .info = 0x0B752u}, /* 1971 */
    {.new_year_day = 775, .info = 0x00B52u}, /* 1972 */
    {.new_year_day = 1129, .info = 0x00B25u}, /* 1973 */
    {.new_year_day = 1483, .info = 0x0964Bu}, /* 1974 */
    {.new_year_day = 1867, .info = 0x00A4Bu}, /* 1975 */
    {.new_year_day = 2221, .info = 0x114ABu}, /* 1976 */
    {.new_year_day = 2605, .info = 0x002ADu}, /* 1977 */
    {.new_year_day = 2959, .info = 0x0056Du}, /* 1978 */
    {.new_year_day = 3314, .info = 0x0CB69u}, /* 1979 */
    {.new_year_day = 3698, .info = 0x00DA9u}, /* 1980 */
    {.new_year_day = 4053, .info = 0x00D92u}, /* 1981 */
    {.new_year_day = 4407, .info = 0x09D25u}, /* 1982 */
    {.new_year_day = 4791, .info = 0x00D25u}, /* 1983 */
    {.new_year_day = 5145, .info = 0x15A4Du}, /* 1984 */
    {.new_year_day = 5529, .info = 0x00A56u}, /* 1985 */
    {.new_year_day = 5883, .info = 0x002B6u}, /* 1986 */
    {.new_year_day = 6237, .info = 0x0C5B5u}, /* 1987 */
    {.new_year_day = 6621, .info = 0x006D5u}, /* 1988 */
    {.new_year_day = 6976, .info = 0x00EA9u}, /* 1989 */
    {.new_year_day = 7331, .info = 0x0BE92u}, /* 1990 */
    {.new_year_day = 7715, .info = 0x00E92u}, /* 1991 */
    {.new_year_day = 8069, .info = 0x00D26u}, /* 1992 */
    {.new_year_day = 8423, .info = 0x06A56u}, /* 1993 */
    {.new_year_day = 8806, .info = 0x00A57u}, /* 1994 */
    {.new_year_day = 9161, .info = 0x114D6u}, /* 1995 */
    {.new_year_day = 9545, .info = 0x0035Au}, /* 1996 */
    {.new_year_day = 9899, .info = 0x006D5u}, /* 1997 */
    {.new_year_day = 10254, .info = 0x0B6C9u}, /* 1998 */
    {.new_year_day = 10638, .info = 0x00749u}, /* 1999 */
    {.new_year_day = 10992, .info = 0x00693u}, /* 2000 */
    {.new_year_day = 11346, .info = 0x0952Bu}, /* 2001 */
    {.new_year_day = 11730, .info = 0x0052Bu}, /* 2002 */
    {.new_year_day = 12084, .info = 0x00A5Bu}, /* 2003 */
    {.new_year_day = 12439, .info = 0x0555Au}, /* 2004 */
    {.new_year_day = 12823, .info = 0x0056Au}, /* 2005 */
    {.new_year_day = 13177, .info = 0x0FB55u}, /* 2006 */
    {.new_year_day = 13562, .info = 0x00BA4u}, /* 2007 */
    {.new_year_day = 13916, .info = 0x00B49u}, /* 2008 */
    {.new_year_day = 14270, .info = 0x0BA93u}, /* 2009 */
    {.new_year_day = 14654, .info = 0x00A95u}, /* 2010 */
    {.new_year_day = 15008, .info = 0x0052Du}, /* 2011 */
    {.new_year_day = 15362, .info = 0x08AADu}, /* 2012 */
    {.new_year_day = 15746, .info = 0x00AB5u}, /* 2013 */
    {.new_year_day = 16101, .info = 0x135AAu}, /* 2014 */
    {.new_year_day = 16485, .info = 0x005D2u}, /* 2015 */
    {.new_year_day = 16839, .info = 0x00DA5u}, /* 2016 */
    {.new_year_day = 17194, .info = 0x0DD4Au}, /* 2017 */
    {.new_year_day = 17578, .info = 0x00D4Au}, /* 2018 */
    {.new_year_day = 17932, .info = 0x00C95u}, /* 2019 */
    {.new_year_day = 18286, .info = 0x0952Eu}, /* 2020 */
    {.new_year_day = 18670, .info = 0x00556u}, /* 2021 */
    {.new_year_day = 19024, .info = 0x00AB5u}, /* 2022 */
    {.new_year_day = 19379, .info = 0x055B2u}, /* 2023 */
    {.new_year_day = 19763, .info = 0x006D2u}, /* 2024 */
    {.new_year_day = 20117, .info = 0x0CEA5u}, /* 2025 */
    {.new_year_day = 20501, .info = 0x00725u}, /* 2026 */
    {.new_year_day = 20855, .info = 0x0064Bu}, /* 2027 */
    {.new_year_day = 21209, .info = 0x0AC97u}, /* 2028 */
    {.new_year_day = 21593, .info = 0x00CABu}, /* 2029 */
    {.new_year_day = 21948, .info = 0x0055Au}, /* 2030 */
    {.new_year_day = 22302, .info = 0x06AD6u}, /* 2031 */
    {.new_year_day = 22686, .info = 0x00B69u}, /* 2032 */
    {.new_year_day = 23041, .info = 0x17752u}, /* 2033 */
    {.new_year_day = 23425, .info = 0x00B52u}, /* 2034 */
    {.new_year_day = 23779, .info = 0x00B25u}, /* 2035 */
    {.new_year_day = 24133, .info = 0x0DA4Bu}, /* 2036 */
    {.new_year_day = 24517, .info = 0x00A4Bu}, /* 2037 */
    {.new_year_day = 24871, .info = 0x004ABu}, /* 2038 */
    {.new_year_day = 25225, .info = 0x0A55Bu}, /* 2039 */
    {.new_year_day = 25609, .info = 0x005ADu}, /* 2040 */
    {.new_year_day = 25964, .info = 0x00B6Au}, /* 2041 */
    {.new_year_day = 26319, .info = 0x05B52u}, /* 2042 */
    {.new_year_day = 26703, .info = 0x00D92u}, /* 2043 */
    {.new_year_day = 27057, .info = 0x0FD25u}, /* 2044 */
    {.new_year_day = 27441, .info = 0x00D25u}, /* 2045 */
    {.new_year_day = 27795, .info = 0x00A55u}, /* 2046 */
    {.new_year_day = 28149, .info = 0x0B4ADu}, /* 2047 */
    {.new_year_day = 28533, .info = 0x004B6u}, /* 2048 */
    {.new_year_day = 28887, .info = 0x005B5u}, /* 2049 */
    {.new_year_day = 29242, .info = 0x06DAAu}, /* 2050 */
    {.new_year_day = 29626, .info = 0x00EC9u}, /* 2051 */
    {.new_year_day = 29981, .info = 0x11E92u}, /* 2052 */
    {.new_year_day = 30365, .info = 0x00E92u}, /* 2053 */
    {.new_year_day = 30719, .info = 0x00D26u}, /* 2054 */
    {.new_year_day = 31073, .info = 0x0CA56u}, /* 2055 */
    {.new_year_day = 31456, .info = 0x00A57u}, /* 2056 */
    {.new_year_day = 31811, .info = 0x00556u}, /* 2057 */
    {.new_year_day = 32165, .info = 0x086D5u}, /* 2058 */
    {.new_year_day = 32549, .info = 0x00755u}, /* 2059 */
    {.new_year_day = 32904, .info = 0x00749u}, /* 2060 */
    {.new_year_day = 33258, .info = 0x06E93u}, /* 2061 */
    {.new_year_day = 33642, .info = 0x00693u}, /* 2062 */
    {.new_year_day = 33996, .info = 0x0F52Bu}, /* 2063 */
    {.new_year_day = 34380, .info = 0x0052Bu}, /* 2064 */
    {.new_year_day = 34734, .info = 0x00A5Bu}, /* 2065 */
    {.new_year_day = 35089, .info = 0x0B55Au}, /* 2066 */
    {.new_year_day = 35473, .info = 0x0056Au}, /* 2067 */
    {.new_year_day = 35827, .info = 0x00B65u}, /* 2068 */
    {.new_year_day = 36182, .info = 0x0974Au}, /* 2069 */
    {.new_year_day = 36566, .info = 0x00B4Au}, /* 2070 */
    {.new_year_day = 36920, .info = 0x11A95u}, /* 2071 */
    {.new_year_day = 37304, .info = 0x00A95u}, /* 2072 */
    {.new_year_day = 37658, .info = 0x0052Du}, /* 2073 */
    {.new_year_day = 38012, .info = 0x0CAADu}, /* 2074 */
    {.new_year_day = 38396, .info = 0x00AB5u}, /* 2075 */
    {.new_year_day = 38751, .info = 0x005AAu}, /* 2076 */
    {.new_year_day = 39105, .info = 0x08BA5u}, /* 2077 */
    {.new_year_day = 39489, .info = 0x00DA5u}, /* 2078 */
    {.new_year_day = 39844, .info = 0x00D4Au}, /* 2079 */
    {.new_year_day = 40198, .info = 0x07C95u}, /* 2080 */
    {.new_year_day = 40582, .info = 0x00C96u}, /* 2081 */
    {.new_year_day = 40936, .info = 0x0F94Eu}, /* 2082 */
    {.new_year_day = 41320, .info = 0x00556u}, /* 2083 */
    {.new_year_day = 41674, .info = 0x00AB5u}, /* 2084 */
    {.new_year_day = 42029, .info = 0x0B5B2u}, /* 2085 */
    {.new_year_day = 42413, .info = 0x006D2u}, /* 2086 */
    {.new_year_day = 42767, .info = 0x00EA5u}, /* 2087 */
    {.new_year_day = 43122, .info = 0x08E4Au}, /* 2088 */
    {.new_year_day = 43505, .info = 0x0068Bu}, /* 2089 */
    {.new_year_day = 43859, .info = 0x10C97u}, /* 2090 */
    {.new_year_day = 44243, .info = 0x004ABu}, /* 2091 */
    {.new_year_day = 44597, .info = 0x0055Bu}, /* 2092 */
    {.new_year_day = 44952, .info = 0x0CAD6u}, /* 2093 */
    {.new_year_day = 45336, .info = 0x00B6Au}, /* 2094 */
    {.new_year_day = 45691, .info = 0x00752u}, /* 2095 */
    {.new_year_day = 46045, .info = 0x09725u}, /* 2096 */
    {.new_year_day = 46429, .info = 0x00B45u}, /* 2097 */
    {.new_year_day = 46783, .info = 0x00A8Bu}, /* 2098 */
    {.new_year_day = 47137, .info = 0x0549Bu}, /* 2099 */
    {.new_year_day = 47521, .info = 0x004ABu}, /* 2100 */
};

static const int32_t s_next_new_year_day = 47875; /* lunar 2101-01-01 */

static const char *const s_stems[] = {
    "甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸",
};

static const char *const s_branches[] = {
    "子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥",
};

static const char *const s_zodiac[] = {
    "鼠", "牛", "虎", "兔", "龙", "蛇", "马", "羊", "猴", "鸡", "狗", "猪",
};

static bool is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static uint8_t days_in_month(int year, uint8_t month)
{
    static const uint8_t s_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return s_days[month - 1];
}

static int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = (unsigned)(year - era * 400);
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void format_ganzhi(char *out, size_t size, unsigned stem, unsigned branch)
{
    (void)snprintf(out, size, "%s%s", s_stems[stem % 10], s_branches[branch % 12]);
}

esp_err_t core_time_lunar_convert(const core_time_local_t *local,
                                  core_lunar_t *out)
{
    if (local == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!local->valid) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (local->year < 1900 || local->year > 2100) {
        return ESP_ERR_NOMI_UNSUPPORTED;
    }
    if (local->month < 1 || local->month > 12
        || local->day < 1
        || local->day > days_in_month(local->year, local->month)) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    int32_t day = (int32_t)days_from_civil(local->year, local->month, local->day);
    size_t count = sizeof s_years / sizeof s_years[0];
    size_t index = count;
    for (size_t i = 0; i < count; ++i) {
        int32_t next = (i + 1 < count) ? s_years[i + 1].new_year_day
                                       : s_next_new_year_day;
        if (day >= s_years[i].new_year_day && day < next) {
            index = i;
            break;
        }
    }
    if (index == count) {
        return ESP_ERR_NOMI_UNSUPPORTED;
    }

    int lunar_year = CORE_LUNAR_FIRST_YEAR + (int)index;
    int32_t offset = day - s_years[index].new_year_day;
    uint32_t info = s_years[index].info;
    unsigned leap = (info >> 13) & 0x0Fu;
    unsigned slots = leap != 0 ? 13u : 12u;
    unsigned slot = 0;
    for (; slot < slots; ++slot) {
        uint8_t month_days = ((info >> slot) & 1u) ? 30u : 29u;
        if (offset < month_days) {
            break;
        }
        offset -= month_days;
    }
    if (slot == slots) {
        return ESP_ERR_NOMI_UNSUPPORTED;
    }

    uint8_t month;
    bool leap_month = false;
    if (leap == 0) {
        month = (uint8_t)(slot + 1);
    } else if (slot < leap) {
        month = (uint8_t)(slot + 1);
    } else if (slot == leap) {
        month = (uint8_t)leap;
        leap_month = true;
    } else {
        month = (uint8_t)slot;
    }

    memset(out, 0, sizeof *out);
    out->year = (int16_t)lunar_year;
    out->month = month;
    out->day = (uint8_t)(offset + 1);
    out->leap_month = leap_month;

    unsigned year_stem = (unsigned)(((lunar_year - 4) % 10 + 10) % 10);
    unsigned year_branch = (unsigned)(((lunar_year - 4) % 12 + 12) % 12);
    format_ganzhi(out->year_ganzhi, sizeof out->year_ganzhi, year_stem,
                  year_branch);
    /* Lunar-month pillar (not a solar-term/BaZi month pillar). */
    unsigned month_stem = (year_stem * 2u + 2u + (unsigned)(month - 1)) % 10u;
    unsigned month_branch = ((unsigned)month + 1u) % 12u;
    format_ganzhi(out->month_ganzhi, sizeof out->month_ganzhi, month_stem,
                  month_branch);
    unsigned day_index = (unsigned)(((day + 17) % 60 + 60) % 60);
    format_ganzhi(out->day_ganzhi, sizeof out->day_ganzhi, day_index % 10,
                  day_index % 12);
    (void)snprintf(out->zodiac, sizeof out->zodiac, "%s",
                   s_zodiac[year_branch % 12]);
    return ESP_OK;
}
