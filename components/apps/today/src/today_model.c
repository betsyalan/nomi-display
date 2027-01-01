#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "today_model.h"
#include "today_text_glyphs.h"

static const char *const s_month_names_zh[] = {
    "正月", "二月", "三月", "四月", "五月", "六月",
    "七月", "八月", "九月", "十月", "冬月", "腊月",
};

static const char *const s_day_names_zh[] = {
    "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九",
    "初十", "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八",
    "十九", "二十", "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七",
    "廿八", "廿九", "三十",
};

static const char *const s_weekdays_zh[] = {
    "周日", "周一", "周二", "周三", "周四", "周五", "周六",
};

static const char *const s_weekdays_en[] = {
    "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat",
};

static const char *const s_months_en[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun",
    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

static const char *const s_conditions_zh[] = {
    "未知", "晴", "多云", "多云", "阴", "雨", "阵雨",
    "雪", "雨夹雪", "雾", "霾", "大风", "雷雨",
};

static const char *const s_conditions_en[] = {
    "Unknown", "Clear", "Partly cloudy", "Cloudy", "Overcast",
    "Rain", "Showers", "Snow", "Sleet", "Fog", "Haze", "Windy",
    "Thunderstorm",
};

static const today_style_palette_t s_palettes[] = {
    [TODAY_CLOCK_CLASSIC] = {
        .text = 0xF2F7FA, .secondary = 0x97A9B8, .muted = 0x8798A6,
        .accent = 0x5DA9FF, .ring_track = 0x0E2233,
        .ring_progress = 0x5DA9FF, .icon_sun = 0xFFD75E,
        .icon_cloud = 0xC9D6E0, .warning = 0xFFB86B,
    },
    [TODAY_CLOCK_MINIMAL] = {
        .text = 0xF5F7F9, .secondary = 0xA6B1BA, .muted = 0x93A0AA,
        .accent = 0xEAF2F8, .ring_track = 0x000000,
        .ring_progress = 0x000000, .icon_sun = 0xD8E0E6,
        .icon_cloud = 0xB2BDC5, .warning = 0xD9C29C,
    },
    [TODAY_CLOCK_SUNSET] = {
        .text = 0xFFE3C0, .secondary = 0xD4B08C, .muted = 0xBE9875,
        .accent = 0xFF9D4D, .ring_track = 0x2A1707,
        .ring_progress = 0xFF9D4D, .icon_sun = 0xFFD08A,
        .icon_cloud = 0xE0B58C, .warning = 0xFFB86B,
    },
    [TODAY_CLOCK_MINT] = {
        .text = 0xC8FFF4, .secondary = 0x83BDB4, .muted = 0x76AAA1,
        .accent = 0x5CE1D1, .ring_track = 0x06231F,
        .ring_progress = 0x5CE1D1, .icon_sun = 0xB8FFF4,
        .icon_cloud = 0x9ADCD1, .warning = 0xFFD08A,
    },
};

static bool style_valid(today_clock_style_t style)
{
    return style >= TODAY_CLOCK_CLASSIC && style <= TODAY_CLOCK_MINT;
}

static bool language_valid(today_language_t language)
{
    return language == TODAY_LANG_ZH_CN || language == TODAY_LANG_EN_US;
}

static bool units_valid(today_units_t units)
{
    return units == TODAY_UNITS_METRIC || units == TODAY_UNITS_IMPERIAL;
}

static today_clock_style_t normalize_style(today_clock_style_t style)
{
    return style_valid(style) ? style : TODAY_CLOCK_CLASSIC;
}

static today_language_t normalize_language(today_language_t language)
{
    return language_valid(language) ? language : TODAY_LANG_ZH_CN;
}

static today_units_t normalize_units(today_units_t units)
{
    return units_valid(units) ? units : TODAY_UNITS_METRIC;
}

static void format_hhmm(int64_t epoch, int32_t offset_sec, char *out,
                        size_t cap)
{
    if (out == NULL || cap == 0) {
        return;
    }
    out[0] = '\0';
    if (epoch <= 0) {
        return;
    }
    int64_t day_sec = epoch % 86400;
    if (day_sec < 0) {
        day_sec += 86400;
    }
    int64_t local_sec = (day_sec + offset_sec) % 86400;
    if (local_sec < 0) {
        local_sec += 86400;
    }
    (void)snprintf(out, cap, "%02d:%02d", (int)(local_sec / 3600),
                   (int)((local_sec % 3600) / 60));
}

static long round_number(double value)
{
    return (long)(value >= 0.0 ? value + 0.5 : value - 0.5);
}

static const char *condition_text(core_weather_cond_t condition,
                                  today_language_t language)
{
    int index = (int)condition;
    if (index < CORE_WEATHER_COND_UNKNOWN
        || index > CORE_WEATHER_COND_THUNDERSTORM) {
        index = CORE_WEATHER_COND_UNKNOWN;
    }
    return language == TODAY_LANG_EN_US ? s_conditions_en[index]
                                        : s_conditions_zh[index];
}

static today_icon_t icon_for_condition(core_weather_cond_t condition)
{
    switch (condition) {
    case CORE_WEATHER_COND_CLEAR:
        return TODAY_ICON_CLEAR;
    case CORE_WEATHER_COND_PARTLY_CLOUDY:
        return TODAY_ICON_PARTLY_CLOUDY;
    case CORE_WEATHER_COND_CLOUDY:
        return TODAY_ICON_CLOUDY;
    case CORE_WEATHER_COND_OVERCAST:
        return TODAY_ICON_OVERCAST;
    case CORE_WEATHER_COND_RAIN:
        return TODAY_ICON_RAIN;
    case CORE_WEATHER_COND_SHOWER:
        return TODAY_ICON_SHOWER;
    case CORE_WEATHER_COND_SNOW:
        return TODAY_ICON_SNOW;
    case CORE_WEATHER_COND_SLEET:
        return TODAY_ICON_SLEET;
    case CORE_WEATHER_COND_FOG:
        return TODAY_ICON_FOG;
    case CORE_WEATHER_COND_HAZE:
        return TODAY_ICON_HAZE;
    case CORE_WEATHER_COND_WINDY:
        return TODAY_ICON_WINDY;
    case CORE_WEATHER_COND_THUNDERSTORM:
        return TODAY_ICON_THUNDERSTORM;
    default:
        return TODAY_ICON_UNKNOWN;
    }
}

static const char *unavailable_text(core_weather_error_t error,
                                    bool fetching,
                                    today_language_t language)
{
    bool en = language == TODAY_LANG_EN_US;
    switch (error) {
    case CORE_WEATHER_ERROR_LOCATION_UNSET:
        return en ? "Weather not configured" : "天气未配置";
    case CORE_WEATHER_ERROR_LOCATION_FAILED:
        return en ? "Location unavailable" : "定位失败";
    case CORE_WEATHER_ERROR_WAITING_NETWORK:
        return en ? "Waiting for network" : "等待网络";
    case CORE_WEATHER_ERROR_WAITING_TIME:
        return en ? "Waiting for time sync" : "等待时间同步";
    default:
        if (error == CORE_WEATHER_ERROR_NONE && fetching) {
            return en ? "Fetching weather…" : "正在获取天气…";
        }
        return en ? "Weather unavailable" : "天气不可用";
    }
}

/* Accept only text the private 20px font can draw. Location names are runtime
   data (user configuration or reverse geocoding); omitting an unrenderable
   name is preferable to displaying missing-glyph boxes. */
static int utf8_decode_one(const unsigned char *text, uint32_t *out)
{
    unsigned char first = text[0];
    if (first < 0x80) {
        *out = first;
        return 1;
    }
    int length = 0;
    uint32_t value = 0;
    if ((first & 0xE0) == 0xC0) {
        length = 2;
        value = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
        length = 3;
        value = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
        length = 4;
        value = first & 0x07;
    } else {
        return 0;
    }
    for (int i = 1; i < length; ++i) {
        if ((text[i] & 0xC0) != 0x80) {
            return 0;
        }
        value = (value << 6) | (text[i] & 0x3F);
    }
    if ((length == 2 && value < 0x80) || (length == 3 && value < 0x800)
        || (length == 4 && value < 0x10000) || value > 0x10FFFF
        || (value >= 0xD800 && value <= 0xDFFF)) {
        return 0;
    }
    *out = value;
    return length;
}

static bool glyph_supported(uint32_t codepoint)
{
    if (codepoint >= 0x20 && codepoint <= 0x7E) {
        return true;
    }
    const unsigned char *glyphs =
        (const unsigned char *)TODAY_TEXT_GLYPHS_UTF8;
    while (*glyphs != '\0') {
        uint32_t candidate = 0;
        int length = utf8_decode_one(glyphs, &candidate);
        if (length <= 0) {
            return false;
        }
        if (candidate == codepoint) {
            return true;
        }
        glyphs += length;
    }
    return false;
}

static bool location_name_renderable(const char *name)
{
    if (name == NULL) {
        return false;
    }
    const unsigned char *cursor = (const unsigned char *)name;
    while (*cursor != '\0') {
        uint32_t codepoint = 0;
        int length = utf8_decode_one(cursor, &codepoint);
        if (length <= 0 || !glyph_supported(codepoint)) {
            return false;
        }
        cursor += length;
    }
    return true;
}

static void format_weather(today_inputs_t const *in, today_view_model_t *out)
{
    today_language_t language = normalize_language(in->language);
    today_units_t units = normalize_units(in->units);
    if (!in->weather_enabled) {
        return;
    }
    const char *humidity_label = "湿度 %";
    const char *wind_label = NULL;
    if (language == TODAY_LANG_EN_US) {
        humidity_label = "Humidity %";
        wind_label = units == TODAY_UNITS_IMPERIAL ? "Wind mph" : "Wind km/h";
    } else {
        wind_label = units == TODAY_UNITS_IMPERIAL ? "风速 mph" : "风速 km/h";
    }
    (void)snprintf(out->humidity_label, sizeof out->humidity_label, "%s",
                   humidity_label);
    (void)snprintf(out->wind_label, sizeof out->wind_label, "%s", wind_label);
    out->icon = TODAY_ICON_PLACEHOLDER;
    if (!in->weather.available) {
        (void)snprintf(out->condition_line, sizeof out->condition_line, "%s",
                       unavailable_text(in->weather.last_error,
                                        in->weather.fetching, language));
        (void)snprintf(out->temperature, sizeof out->temperature, "%s", "--");
        (void)snprintf(out->range, sizeof out->range, "%s %s · %s %s",
                       language == TODAY_LANG_EN_US ? "H" : "高", "--",
                       language == TODAY_LANG_EN_US ? "L" : "低", "--");
        (void)snprintf(out->humidity, sizeof out->humidity, "%s", "--");
        (void)snprintf(out->wind, sizeof out->wind, "%s", "--");
        out->status[0] = '\0';
        return;
    }
    out->icon = icon_for_condition(in->weather.condition);
    const char *condition = condition_text(in->weather.condition, language);
    if (in->weather.location_name[0] != '\0'
        && location_name_renderable(in->weather.location_name)) {
        (void)snprintf(out->condition_line, sizeof out->condition_line,
                       "%s · %s", condition, in->weather.location_name);
    } else {
        (void)snprintf(out->condition_line, sizeof out->condition_line, "%s",
                       condition);
    }

    if (isfinite(in->weather.temperature_c)) {
        double converted = in->weather.temperature_c;
        if (units == TODAY_UNITS_IMPERIAL) {
            converted = converted * 9.0 / 5.0 + 32.0;
        }
        (void)snprintf(out->temperature, sizeof out->temperature, "%ld°%c",
                       round_number(converted),
                       units == TODAY_UNITS_IMPERIAL ? 'F' : 'C');
    } else {
        (void)snprintf(out->temperature, sizeof out->temperature, "%s", "--");
    }

    char min_text[24] = "--";
    char max_text[24] = "--";
    if (isfinite(in->weather.temp_min_c)) {
        double value = in->weather.temp_min_c;
        if (units == TODAY_UNITS_IMPERIAL) {
            value = value * 9.0 / 5.0 + 32.0;
        }
        (void)snprintf(min_text, sizeof min_text, "%ld°", round_number(value));
    }
    if (isfinite(in->weather.temp_max_c)) {
        double value = in->weather.temp_max_c;
        if (units == TODAY_UNITS_IMPERIAL) {
            value = value * 9.0 / 5.0 + 32.0;
        }
        (void)snprintf(max_text, sizeof max_text, "%ld°", round_number(value));
    }
    (void)snprintf(out->range, sizeof out->range, "%s %s · %s %s",
                   language == TODAY_LANG_EN_US ? "H" : "高", max_text,
                   language == TODAY_LANG_EN_US ? "L" : "低", min_text);

    if (in->weather.has_humidity && in->weather.humidity_pct <= 100) {
        (void)snprintf(out->humidity, sizeof out->humidity, "%u",
                       (unsigned)in->weather.humidity_pct);
    } else {
        (void)snprintf(out->humidity, sizeof out->humidity, "%s", "--");
    }
    if (in->weather.has_wind_speed && isfinite(in->weather.wind_speed_kmh)
        && in->weather.wind_speed_kmh >= 0.0f) {
        double value = in->weather.wind_speed_kmh;
        if (units == TODAY_UNITS_IMPERIAL) {
            value *= 0.621371;
        }
        (void)snprintf(out->wind, sizeof out->wind, "%ld",
                       round_number(value));
    } else {
        (void)snprintf(out->wind, sizeof out->wind, "%s", "--");
    }

    out->status[0] = '\0';
    if (in->weather.last_error == CORE_WEATHER_ERROR_LOCATION_FAILED) {
        (void)snprintf(out->status, sizeof out->status, "%s",
                       language == TODAY_LANG_EN_US ? "Location unavailable"
                                                    : "定位失败");
        return;
    }
    if (!in->time_valid) {
        (void)snprintf(out->status, sizeof out->status, "%s",
                       language == TODAY_LANG_EN_US ? "Offline" : "离线");
        return;
    }
    char updated[16] = {0};
    format_hhmm(in->weather.fetched_at, in->local.utc_offset_sec, updated,
                sizeof updated);
    bool fresh_now = in->now_epoch < in->weather.valid_until;
    if (in->weather.last_error != CORE_WEATHER_ERROR_NONE) {
        if (in->weather.fetched_at > 0 && updated[0] != '\0') {
            (void)snprintf(out->status, sizeof out->status, "%s · %s %s",
                           language == TODAY_LANG_EN_US ? "Offline" : "离线",
                           language == TODAY_LANG_EN_US ? "Updated"
                                                        : "更新于",
                           updated);
        } else {
            (void)snprintf(out->status, sizeof out->status, "%s",
                           language == TODAY_LANG_EN_US ? "Offline" : "离线");
        }
    } else if (!fresh_now) {
        if (in->weather.fetched_at > 0 && updated[0] != '\0') {
            (void)snprintf(out->status, sizeof out->status, "%s · %s",
                           language == TODAY_LANG_EN_US ? "Data stale"
                                                        : "数据已过期",
                           updated);
        } else {
            (void)snprintf(out->status, sizeof out->status, "%s",
                           language == TODAY_LANG_EN_US ? "Data stale"
                                                        : "数据已过期");
        }
    }
}

esp_err_t today_model_compute(const today_inputs_t *in,
                              today_view_model_t *out)
{
    if (in == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memset(out, 0, sizeof *out);
    out->style = normalize_style(in->settings.clock_style);
    today_language_t language = normalize_language(in->language);
    out->show_weather = in->weather_enabled;
    out->show_ring = out->style != TODAY_CLOCK_MINIMAL;
    out->show_ticks = out->style != TODAY_CLOCK_MINIMAL;
    out->icon = TODAY_ICON_PLACEHOLDER;

    if (!in->time_valid) {
        (void)snprintf(out->clock, sizeof out->clock, "%s", "--:--");
        out->seconds[0] = '\0';
        out->date[0] = '\0';
        (void)snprintf(out->date, sizeof out->date, "%s",
                       language == TODAY_LANG_EN_US ? "Waiting for time sync"
                                                    : "等待时间同步");
        out->lunar[0] = '\0';
        out->progress = 0;
        out->show_seconds = false;
        out->show_lunar = false;
    } else {
        uint8_t weekday = in->local.weekday % 7u;
        if (language == TODAY_LANG_EN_US) {
            uint8_t month = in->local.month;
            const char *month_name = month >= 1 && month <= 12
                                         ? s_months_en[month - 1]
                                         : "?";
            (void)snprintf(out->date, sizeof out->date, "%s, %s %u",
                           s_weekdays_en[weekday], month_name,
                           (unsigned)in->local.day);
        } else {
            (void)snprintf(out->date, sizeof out->date, "%u月%u日 %s",
                           (unsigned)in->local.month,
                           (unsigned)in->local.day, s_weekdays_zh[weekday]);
        }
        (void)snprintf(out->clock, sizeof out->clock, "%02u:%02u",
                       (unsigned)in->local.hour, (unsigned)in->local.minute);
        out->show_seconds = in->settings.show_seconds;
        if (out->show_seconds) {
            (void)snprintf(out->seconds, sizeof out->seconds, ":%02u",
                           (unsigned)in->local.second);
        }
        int total_sec = (int)in->local.hour * 3600
                        + (int)in->local.minute * 60
                        + (int)in->local.second;
        if (total_sec < 0) {
            total_sec = 0;
        }
        if (total_sec > 86399) {
            total_sec = 86399;
        }
        out->progress = (total_sec * 100) / 86400;
        out->show_lunar = in->settings.show_lunar && in->lunar_valid
                          && in->lunar.month >= 1 && in->lunar.month <= 12
                          && in->lunar.day >= 1 && in->lunar.day <= 30;
        if (out->show_lunar) {
            const char *month = s_month_names_zh[in->lunar.month - 1];
            const char *day = s_day_names_zh[in->lunar.day - 1];
            const char *leap = in->lunar.leap_month ? "闰" : "";
            if (language == TODAY_LANG_EN_US) {
                (void)snprintf(out->lunar, sizeof out->lunar,
                               "Lunar · %s年%s%s%s · %s日",
                               in->lunar.year_ganzhi, leap, month, day,
                               in->lunar.day_ganzhi);
            } else {
                (void)snprintf(out->lunar, sizeof out->lunar,
                               "农历%s年%s%s%s · %s日",
                               in->lunar.year_ganzhi, leap, month, day,
                               in->lunar.day_ganzhi);
            }
        }
    }
    format_weather(in, out);
    return ESP_OK;
}

const today_style_palette_t *today_style_palette(today_clock_style_t style)
{
    if (!style_valid(style)) {
        style = TODAY_CLOCK_CLASSIC;
    }
    return &s_palettes[style];
}

today_clock_style_t today_clock_style_from_string(const char *text)
{
    if (text == NULL) {
        return TODAY_CLOCK_CLASSIC;
    }
    if (strcmp(text, "minimal") == 0) {
        return TODAY_CLOCK_MINIMAL;
    }
    if (strcmp(text, "sunset") == 0) {
        return TODAY_CLOCK_SUNSET;
    }
    if (strcmp(text, "mint") == 0) {
        return TODAY_CLOCK_MINT;
    }
    return TODAY_CLOCK_CLASSIC;
}

today_language_t today_language_from_string(const char *text)
{
    return text != NULL && strcmp(text, "en-US") == 0 ? TODAY_LANG_EN_US
                                                       : TODAY_LANG_ZH_CN;
}

today_units_t today_units_from_string(const char *text)
{
    return text != NULL && strcmp(text, "imperial") == 0
               ? TODAY_UNITS_IMPERIAL
               : TODAY_UNITS_METRIC;
}
