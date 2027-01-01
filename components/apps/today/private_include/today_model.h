#ifndef TODAY_MODEL_H
#define TODAY_MODEL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"
#include "nomi/time.h"
#include "nomi/weather.h"

typedef enum {
    TODAY_CLOCK_CLASSIC = 0,
    TODAY_CLOCK_MINIMAL,
    TODAY_CLOCK_SUNSET,
    TODAY_CLOCK_MINT,
} today_clock_style_t;

typedef enum {
    TODAY_LANG_ZH_CN = 0,
    TODAY_LANG_EN_US,
} today_language_t;

typedef enum {
    TODAY_UNITS_METRIC = 0,
    TODAY_UNITS_IMPERIAL,
} today_units_t;

typedef enum {
    TODAY_ICON_PLACEHOLDER = 0,
    TODAY_ICON_CLEAR,
    TODAY_ICON_PARTLY_CLOUDY,
    TODAY_ICON_CLOUDY,
    TODAY_ICON_OVERCAST,
    TODAY_ICON_RAIN,
    TODAY_ICON_SHOWER,
    TODAY_ICON_SNOW,
    TODAY_ICON_SLEET,
    TODAY_ICON_FOG,
    TODAY_ICON_HAZE,
    TODAY_ICON_WINDY,
    TODAY_ICON_THUNDERSTORM,
    TODAY_ICON_UNKNOWN,
} today_icon_t;

typedef struct {
    today_clock_style_t clock_style;
    bool show_seconds;
    bool show_lunar;
} today_settings_t;

typedef struct {
    bool time_valid;
    int64_t now_epoch;
    core_time_local_t local;
    bool lunar_valid;
    core_lunar_t lunar;
    bool weather_enabled;
    core_weather_snapshot_t weather;
    today_language_t language;
    today_units_t units;
    today_settings_t settings;
} today_inputs_t;

typedef struct {
    char clock[8];
    char seconds[8];
    char date[64];
    char lunar[96];
    char condition_line[160];
    char temperature[24];
    char range[64];
    char humidity[24];
    char wind[32];
    char status[96];
    int progress;
    today_icon_t icon;
    today_clock_style_t style;
    bool show_weather;
    bool show_ring;
    bool show_ticks;
    bool show_seconds;
    bool show_lunar;
    char humidity_label[24];
    char wind_label[24];
} today_view_model_t;

typedef struct {
    uint32_t text;
    uint32_t secondary;
    uint32_t muted;
    uint32_t accent;
    uint32_t ring_track;
    uint32_t ring_progress;
    uint32_t icon_sun;
    uint32_t icon_cloud;
    uint32_t warning;
} today_style_palette_t;

esp_err_t today_model_compute(const today_inputs_t *in,
                              today_view_model_t *out);
const today_style_palette_t *today_style_palette(today_clock_style_t style);
today_clock_style_t today_clock_style_from_string(const char *text);
today_language_t today_language_from_string(const char *text);
today_units_t today_units_from_string(const char *text);

#endif
