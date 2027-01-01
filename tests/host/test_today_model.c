#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_sdk.h"
#include "nomi/config_internal.h"
#include "today_model.h"
#include "today_settings.h"
#include "test_support.h"

static core_time_local_t make_local(void)
{
    core_time_local_t local = {
        .year = 2026,
        .month = 12,
        .day = 30,
        .hour = 9,
        .minute = 41,
        .second = 23,
        .weekday = 3,
        .utc_offset_sec = 28800,
        .valid = true,
        .synced = false,
    };
    return local;
}

static core_lunar_t make_lunar(void)
{
    core_lunar_t lunar = {0};
    lunar.year = 2026;
    lunar.month = 11;
    lunar.day = 10;
    (void)snprintf(lunar.year_ganzhi, sizeof lunar.year_ganzhi, "%s", "丙午");
    (void)snprintf(lunar.month_ganzhi, sizeof lunar.month_ganzhi, "%s", "庚子");
    (void)snprintf(lunar.day_ganzhi, sizeof lunar.day_ganzhi, "%s", "壬辰");
    return lunar;
}

static core_weather_snapshot_t make_weather(void)
{
    core_weather_snapshot_t weather = {0};
    weather.available = true;
    weather.fresh = true;
    weather.condition = CORE_WEATHER_COND_PARTLY_CLOUDY;
    weather.temperature_c = 9.4f;
    weather.temp_min_c = 9.0f;
    weather.temp_max_c = 16.2f;
    weather.humidity_pct = 62;
    weather.wind_speed_kmh = 9.0f;
    weather.wind_direction_deg = 90;
    weather.fetched_at = 1767225600;
    weather.valid_until = 1767227400;
    weather.has_humidity = true;
    weather.has_wind_speed = true;
    (void)snprintf(weather.location_name, sizeof weather.location_name, "%s",
                   "上海");
    return weather;
}

static today_inputs_t make_input(void)
{
    today_inputs_t in = {0};
    in.time_valid = true;
    in.now_epoch = 1767225660;
    in.local = make_local();
    in.lunar_valid = true;
    in.lunar = make_lunar();
    in.weather_enabled = true;
    in.weather.available = false;
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
    in.language = TODAY_LANG_ZH_CN;
    in.units = TODAY_UNITS_METRIC;
    in.settings.clock_style = TODAY_CLOCK_CLASSIC;
    in.settings.show_seconds = true;
    in.settings.show_lunar = true;
    return in;
}

static int column_labels_are(const today_view_model_t *out,
                             const char *humidity_label,
                             const char *wind_label)
{
    TEST_ASSERT(strcmp(out->humidity_label, humidity_label) == 0);
    TEST_ASSERT(strcmp(out->wind_label, wind_label) == 0);
    return 0;
}

static int test_time_date_progress(void)
{
    today_inputs_t in = make_input();
    today_view_model_t out;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.clock, "09:41") == 0);
    TEST_ASSERT(strcmp(out.seconds, ":23") == 0);
    TEST_ASSERT(strcmp(out.date, "12月30日 周三") == 0);
    TEST_ASSERT(strcmp(out.lunar, "农历丙午年冬月初十 · 壬辰日") == 0);
    TEST_ASSERT(out.progress == 40);
    TEST_ASSERT(out.show_ring && out.show_ticks && out.show_seconds
                && out.show_lunar && out.show_weather);
    TEST_ASSERT(out.icon == TODAY_ICON_PLACEHOLDER);
    TEST_ASSERT(strcmp(out.condition_line, "天气未配置") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);

    in.language = TODAY_LANG_EN_US;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.date, "Wed, Dec 30") == 0);
    TEST_ASSERT(strcmp(out.lunar, "Lunar · 丙午年冬月初十 · 壬辰日") == 0);

    in.settings.show_seconds = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.clock, "09:41") == 0);
    TEST_ASSERT(strcmp(out.seconds, "") == 0);
    TEST_ASSERT(!out.show_seconds);

    in.settings.show_seconds = true;
    in.time_valid = false;
    in.local.valid = false;
    in.now_epoch = 0;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.clock, "--:--") == 0);
    TEST_ASSERT(strcmp(out.seconds, "") == 0);
    TEST_ASSERT(strcmp(out.date, "Waiting for time sync") == 0);
    TEST_ASSERT(strcmp(out.lunar, "") == 0);
    TEST_ASSERT(out.progress == 0);
    TEST_ASSERT(out.show_ring && out.show_ticks);
    TEST_ASSERT(!out.show_seconds && !out.show_lunar);
    return 0;
}

static int test_lunar_formats_and_visibility(void)
{
    today_inputs_t in = make_input();
    today_view_model_t out;
    in.lunar.month = 1;
    in.lunar.day = 1;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.lunar, "农历丙午年正月初一 · 壬辰日") == 0);
    in.lunar.month = 12;
    in.lunar.day = 30;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.lunar, "农历丙午年腊月三十 · 壬辰日") == 0);
    in.lunar.month = 11;
    in.lunar.leap_month = true;
    in.lunar.day = 10;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.lunar, "农历丙午年闰冬月初十 · 壬辰日") == 0);
    in.lunar.leap_month = false;
    in.settings.show_lunar = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.lunar, "") == 0 && !out.show_lunar);
    in.settings.show_lunar = true;
    in.lunar_valid = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.lunar, "") == 0 && !out.show_lunar);
    return 0;
}

static int test_weather_normal_and_units(void)
{
    today_inputs_t in = make_input();
    in.weather = make_weather();
    today_view_model_t out;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(out.icon == TODAY_ICON_PARTLY_CLOUDY);
    TEST_ASSERT(strcmp(out.condition_line, "多云 · 上海") == 0);
    TEST_ASSERT(strcmp(out.temperature, "9°C") == 0);
    TEST_ASSERT(strcmp(out.range, "高 16° · 低 9°") == 0);
    TEST_ASSERT(strcmp(out.humidity, "62") == 0);
    TEST_ASSERT(strcmp(out.wind, "9") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);
    TEST_ASSERT(strcmp(out.status, "") == 0);

    (void)snprintf(in.weather.location_name, sizeof in.weather.location_name,
                   "%s", "上海市浦东新区");
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "多云 · 上海市浦东新区") == 0);
    char long_name[64];
    (void)snprintf(long_name, sizeof long_name, "%s%s%s", "上海市浦东新区",
                   "上海市浦东新区", "上海市浦东新区");
    TEST_ASSERT(strlen(long_name) == 63);
    (void)snprintf(in.weather.location_name, sizeof in.weather.location_name,
                   "%s", long_name);
    char expected_line[160];
    (void)snprintf(expected_line, sizeof expected_line, "%s · %s", "多云",
                   long_name);
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, expected_line) == 0);
    (void)snprintf(in.weather.location_name, sizeof in.weather.location_name,
                   "%s", "東京");
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "多云") == 0);
    (void)snprintf(in.weather.location_name, sizeof in.weather.location_name,
                   "%s", "上海");

    in.units = TODAY_UNITS_IMPERIAL;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.temperature, "49°F") == 0);
    TEST_ASSERT(strcmp(out.range, "高 61° · 低 48°") == 0);
    TEST_ASSERT(strcmp(out.wind, "6") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 mph") == 0);

    in.weather.has_humidity = true;
    in.weather.humidity_pct = 0;
    in.weather.has_wind_speed = true;
    in.weather.wind_speed_kmh = 0.0f;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.humidity, "0") == 0);
    TEST_ASSERT(strcmp(out.wind, "0") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 mph") == 0);
    in.units = TODAY_UNITS_METRIC;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.humidity, "0") == 0);
    TEST_ASSERT(strcmp(out.wind, "0") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);

    in.weather = make_weather();
    in.language = TODAY_LANG_EN_US;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Partly cloudy · 上海") == 0);
    TEST_ASSERT(strcmp(out.temperature, "9°C") == 0);
    TEST_ASSERT(strcmp(out.range, "H 16° · L 9°") == 0);
    TEST_ASSERT(strcmp(out.humidity, "62") == 0);
    TEST_ASSERT(strcmp(out.wind, "9") == 0);
    TEST_ASSERT(column_labels_are(&out, "Humidity %", "Wind km/h") == 0);

    in.weather = make_weather();
    in.language = TODAY_LANG_ZH_CN;
    in.local.hour = 23;
    in.local.minute = 59;
    in.local.second = 59;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(out.progress == 99);
    in.local.hour = 0;
    in.local.minute = 0;
    in.local.second = 0;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(out.progress == 0);

    in.weather.temperature_c = -5.4f;
    in.weather.temp_min_c = NAN;
    in.weather.temp_max_c = NAN;
    in.weather.has_humidity = false;
    in.weather.has_wind_speed = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.temperature, "-5°C") == 0);
    TEST_ASSERT(strcmp(out.range, "高 -- · 低 --") == 0);
    TEST_ASSERT(strcmp(out.humidity, "--") == 0);
    TEST_ASSERT(strcmp(out.wind, "--") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);
    return 0;
}

static int test_column_labels_matrix(void)
{
    static const struct {
        today_language_t language;
        today_units_t units;
        const char *humidity_label;
        const char *wind_label;
        const char *wind_value;
    } cases[] = {
        {TODAY_LANG_ZH_CN, TODAY_UNITS_METRIC, "湿度 %", "风速 km/h", "9"},
        {TODAY_LANG_ZH_CN, TODAY_UNITS_IMPERIAL, "湿度 %", "风速 mph", "6"},
        {TODAY_LANG_EN_US, TODAY_UNITS_METRIC, "Humidity %", "Wind km/h", "9"},
        {TODAY_LANG_EN_US, TODAY_UNITS_IMPERIAL, "Humidity %", "Wind mph", "6"},
    };
    today_inputs_t in = make_input();
    in.weather = make_weather();
    today_view_model_t out;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        in.language = cases[i].language;
        in.units = cases[i].units;
        TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
        TEST_ASSERT(column_labels_are(&out, cases[i].humidity_label,
                                      cases[i].wind_label) == 0);
        TEST_ASSERT(strcmp(out.humidity, "62") == 0);
        TEST_ASSERT(strcmp(out.wind, cases[i].wind_value) == 0);
    }

    in.language = TODAY_LANG_EN_US;
    in.units = TODAY_UNITS_IMPERIAL;
    in.weather.available = false;
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_FAILED;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(column_labels_are(&out, "Humidity %", "Wind mph") == 0);
    TEST_ASSERT(strcmp(out.humidity, "--") == 0);
    TEST_ASSERT(strcmp(out.wind, "--") == 0);

    in.weather_enabled = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.humidity_label, "") == 0);
    TEST_ASSERT(strcmp(out.wind_label, "") == 0);
    TEST_ASSERT(strcmp(out.humidity, "") == 0);
    TEST_ASSERT(strcmp(out.wind, "") == 0);

    in.weather_enabled = true;
    in.weather = make_weather();
    in.language = (today_language_t)99;
    in.units = (today_units_t)99;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);
    TEST_ASSERT(strcmp(out.humidity, "62") == 0);
    TEST_ASSERT(strcmp(out.wind, "9") == 0);
    return 0;
}

static int test_weather_conditions(void)
{
    static const char *const zh_conditions[] = {
        "未知", "晴", "多云", "多云", "阴", "雨", "阵雨",
        "雪", "雨夹雪", "雾", "霾", "大风", "雷雨"};
    static const char *const en_conditions[] = {
        "Unknown", "Clear", "Partly cloudy", "Cloudy", "Overcast",
        "Rain", "Showers", "Snow", "Sleet", "Fog", "Haze", "Windy",
        "Thunderstorm"};
    today_inputs_t in = make_input();
    today_view_model_t out;
    in.weather = make_weather();
    in.weather.location_name[0] = '\0';
    for (int i = CORE_WEATHER_COND_UNKNOWN;
         i <= CORE_WEATHER_COND_THUNDERSTORM; ++i) {
        in.weather.condition = (core_weather_cond_t)i;
        in.language = TODAY_LANG_ZH_CN;
        TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
        TEST_ASSERT(strcmp(out.condition_line, zh_conditions[i]) == 0);
        in.language = TODAY_LANG_EN_US;
        TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
        TEST_ASSERT(strcmp(out.condition_line, en_conditions[i]) == 0);
    }
    in.weather.condition = (core_weather_cond_t)99;
    in.language = TODAY_LANG_ZH_CN;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "未知") == 0);
    TEST_ASSERT(out.icon == TODAY_ICON_UNKNOWN);
    in.language = TODAY_LANG_EN_US;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Unknown") == 0);
    return 0;
}

static int test_weather_states(void)
{
    today_inputs_t in = make_input();
    today_view_model_t out;
    in.weather.available = false;
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "天气未配置") == 0);
    TEST_ASSERT(strcmp(out.temperature, "--") == 0);
    TEST_ASSERT(strcmp(out.range, "高 -- · 低 --") == 0);
    TEST_ASSERT(strcmp(out.humidity, "--") == 0);
    TEST_ASSERT(strcmp(out.wind, "--") == 0);
    TEST_ASSERT(strcmp(out.status, "") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);

    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_FAILED;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "定位失败") == 0);
    TEST_ASSERT(out.icon == TODAY_ICON_PLACEHOLDER);
    TEST_ASSERT(strcmp(out.temperature, "--") == 0);
    TEST_ASSERT(strcmp(out.range, "高 -- · 低 --") == 0);
    TEST_ASSERT(strcmp(out.humidity, "--") == 0);
    TEST_ASSERT(strcmp(out.wind, "--") == 0);
    TEST_ASSERT(strcmp(out.status, "") == 0);

    in.weather.last_error = CORE_WEATHER_ERROR_WAITING_NETWORK;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "等待网络") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_WAITING_TIME;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "等待时间同步") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_NONE;
    in.weather.fetching = true;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "正在获取天气…") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_PROVIDER;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "天气不可用") == 0);
    in.weather.fetching = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "天气不可用") == 0);

    in.weather.last_error = CORE_WEATHER_ERROR_WAITING_NETWORK;
    in.weather.fetching = true;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "等待网络") == 0);
    in.weather.fetching = false;

    const core_weather_error_t unavailable_errors[] = {
        CORE_WEATHER_ERROR_PROVIDER, CORE_WEATHER_ERROR_PARSE,
        CORE_WEATHER_ERROR_TIMEOUT, CORE_WEATHER_ERROR_STORAGE,
        CORE_WEATHER_ERROR_UNSUPPORTED,
    };
    for (size_t i = 0;
         i < sizeof unavailable_errors / sizeof unavailable_errors[0]; ++i) {
        in.weather.last_error = unavailable_errors[i];
        TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
        TEST_ASSERT(strcmp(out.condition_line, "天气不可用") == 0);
    }
    in.language = TODAY_LANG_EN_US;
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Weather not configured") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_FAILED;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Location unavailable") == 0);
    TEST_ASSERT(out.icon == TODAY_ICON_PLACEHOLDER);
    TEST_ASSERT(strcmp(out.temperature, "--") == 0);
    TEST_ASSERT(strcmp(out.range, "H -- · L --") == 0);
    TEST_ASSERT(strcmp(out.humidity, "--") == 0);
    TEST_ASSERT(strcmp(out.wind, "--") == 0);
    TEST_ASSERT(strcmp(out.status, "") == 0);
    TEST_ASSERT(column_labels_are(&out, "Humidity %", "Wind km/h") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_WAITING_NETWORK;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Waiting for network") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_WAITING_TIME;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Waiting for time sync") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_NONE;
    in.weather.fetching = true;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Fetching weather…") == 0);
    in.weather.last_error = CORE_WEATHER_ERROR_TIMEOUT;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.condition_line, "Weather unavailable") == 0);
    in.weather.fetching = false;
    in.language = TODAY_LANG_ZH_CN;

    in.weather = make_weather();
    in.weather.last_error = CORE_WEATHER_ERROR_PROVIDER;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "离线 · 更新于 08:00") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);

    in.weather = make_weather();
    in.weather.last_error = CORE_WEATHER_ERROR_LOCATION_FAILED;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "定位失败") == 0);
    TEST_ASSERT(out.icon == TODAY_ICON_PARTLY_CLOUDY);
    TEST_ASSERT(strcmp(out.condition_line, "多云 · 上海") == 0);
    TEST_ASSERT(strcmp(out.temperature, "9°C") == 0);
    TEST_ASSERT(strcmp(out.range, "高 16° · 低 9°") == 0);
    TEST_ASSERT(strcmp(out.humidity, "62") == 0);
    TEST_ASSERT(strcmp(out.wind, "9") == 0);
    TEST_ASSERT(column_labels_are(&out, "湿度 %", "风速 km/h") == 0);
    in.language = TODAY_LANG_EN_US;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "Location unavailable") == 0);
    TEST_ASSERT(strcmp(out.condition_line, "Partly cloudy · 上海") == 0);
    TEST_ASSERT(strcmp(out.temperature, "9°C") == 0);
    TEST_ASSERT(strcmp(out.humidity, "62") == 0);
    TEST_ASSERT(strcmp(out.wind, "9") == 0);
    TEST_ASSERT(column_labels_are(&out, "Humidity %", "Wind km/h") == 0);
    in.language = TODAY_LANG_ZH_CN;
    in.time_valid = false;
    in.local = (core_time_local_t){0};
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "定位失败") == 0);
    in.time_valid = true;
    in.local = make_local();
    in.weather = make_weather();
    in.weather.last_error = CORE_WEATHER_ERROR_NONE;
    in.weather.valid_until = in.now_epoch - 1;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "数据已过期 · 08:00") == 0);
    in.weather.valid_until = in.now_epoch;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "数据已过期 · 08:00") == 0);
    in.weather.valid_until = in.now_epoch + 1;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "") == 0);
    in.weather.valid_until = in.now_epoch - 1;
    in.language = TODAY_LANG_EN_US;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "Data stale · 08:00") == 0);
    in.time_valid = false;
    in.local.valid = false;
    in.now_epoch = 0;
    in.weather = make_weather();
    in.weather.last_error = CORE_WEATHER_ERROR_PROVIDER;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(strcmp(out.status, "Offline") == 0);

    in.weather_enabled = false;
    TEST_ASSERT(today_model_compute(&in, &out) == ESP_OK);
    TEST_ASSERT(!out.show_weather);
    TEST_ASSERT(strcmp(out.condition_line, "") == 0);
    TEST_ASSERT(strcmp(out.temperature, "") == 0);
    TEST_ASSERT(strcmp(out.range, "") == 0);
    TEST_ASSERT(strcmp(out.humidity, "") == 0);
    TEST_ASSERT(strcmp(out.wind, "") == 0);
    TEST_ASSERT(strcmp(out.humidity_label, "") == 0);
    TEST_ASSERT(strcmp(out.wind_label, "") == 0);
    TEST_ASSERT(strcmp(out.status, "") == 0);
    return 0;
}

static int test_style_palette_and_fallbacks(void)
{
    const today_style_palette_t *classic =
        today_style_palette(TODAY_CLOCK_CLASSIC);
    TEST_ASSERT(classic != NULL);
    TEST_ASSERT(classic->text == 0xF2F7FA && classic->secondary == 0x97A9B8
                && classic->muted == 0x8798A6 && classic->accent == 0x5DA9FF
                && classic->ring_track == 0x0E2233
                && classic->ring_progress == 0x5DA9FF
                && classic->icon_sun == 0xFFD75E
                && classic->icon_cloud == 0xC9D6E0
                && classic->warning == 0xFFB86B);
    const today_style_palette_t *sunset =
        today_style_palette(TODAY_CLOCK_SUNSET);
    TEST_ASSERT(sunset->text == 0xFFE3C0 && sunset->accent == 0xFF9D4D
                && sunset->ring_track == 0x2A1707);
    const today_style_palette_t *mint =
        today_style_palette(TODAY_CLOCK_MINT);
    TEST_ASSERT(mint->text == 0xC8FFF4 && mint->accent == 0x5CE1D1
                && mint->ring_track == 0x06231F);
    const today_style_palette_t *minimal =
        today_style_palette(TODAY_CLOCK_MINIMAL);
    TEST_ASSERT(minimal->text == 0xF5F7F9
                && minimal->ring_track == 0
                && minimal->ring_progress == 0);
    TEST_ASSERT(today_clock_style_from_string("mint") == TODAY_CLOCK_MINT);
    TEST_ASSERT(today_clock_style_from_string("bogus")
                == TODAY_CLOCK_CLASSIC);
    TEST_ASSERT(today_clock_style_from_string(NULL)
                == TODAY_CLOCK_CLASSIC);
    TEST_ASSERT(today_language_from_string("en-US") == TODAY_LANG_EN_US);
    TEST_ASSERT(today_language_from_string("xx") == TODAY_LANG_ZH_CN);
    TEST_ASSERT(today_units_from_string("imperial") == TODAY_UNITS_IMPERIAL);
    TEST_ASSERT(today_units_from_string("xx") == TODAY_UNITS_METRIC);

    today_inputs_t in2 = make_input();
    today_view_model_t out;
    in2.settings.clock_style = TODAY_CLOCK_MINIMAL;
    TEST_ASSERT(today_model_compute(&in2, &out) == ESP_OK);
    TEST_ASSERT(!out.show_ring && !out.show_ticks);
    TEST_ASSERT(out.style == TODAY_CLOCK_MINIMAL);
    in2.settings.clock_style = (today_clock_style_t)99;
    TEST_ASSERT(today_model_compute(&in2, &out) == ESP_OK);
    TEST_ASSERT(out.style == TODAY_CLOCK_CLASSIC);
    return 0;
}

static int test_settings_schema(void)
{
    size_t count = 0;
    const core_config_setting_t *schema = today_settings_schema(&count);
    TEST_ASSERT(schema != NULL && count == 3);
    TEST_ASSERT(core_config_validate_settings(schema, count, APP_SETTINGS_MAX,
                                              true) == ESP_OK);
    TEST_ASSERT(strcmp(schema[0].id, "clock_style") == 0);
    TEST_ASSERT(schema[0].type == CORE_CFG_TYPE_ENUM
                && schema[0].has_default
                && strcmp(schema[0].default_string, "classic") == 0
                && schema[0].option_count == 4);
    TEST_ASSERT(strcmp(schema[0].options[0].value, "classic") == 0);
    TEST_ASSERT(strcmp(schema[0].options[1].value, "minimal") == 0);
    TEST_ASSERT(strcmp(schema[0].options[2].value, "sunset") == 0);
    TEST_ASSERT(strcmp(schema[0].options[3].value, "mint") == 0);
    TEST_ASSERT(strcmp(schema[1].id, "show_seconds") == 0);
    TEST_ASSERT(schema[1].type == CORE_CFG_TYPE_BOOL
                && schema[1].has_default && schema[1].default_bool);
    TEST_ASSERT(strcmp(schema[2].id, "show_lunar") == 0);
    TEST_ASSERT(schema[2].type == CORE_CFG_TYPE_BOOL
                && schema[2].has_default && schema[2].default_bool);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_time_date_progress", test_time_date_progress},
        {"test_lunar_formats_and_visibility",
         test_lunar_formats_and_visibility},
        {"test_weather_normal_and_units", test_weather_normal_and_units},
        {"test_column_labels_matrix", test_column_labels_matrix},
        {"test_weather_conditions", test_weather_conditions},
        {"test_weather_states", test_weather_states},
        {"test_style_palette_and_fallbacks",
         test_style_palette_and_fallbacks},
        {"test_settings_schema", test_settings_schema},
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
    printf("OK: test_today_model\n");
    return 0;
}
