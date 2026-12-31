#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "today_model.h"
#include "today_view.h"

#define TODAY_PI 3.14159265358979323846
#define TODAY_SCREEN_SIZE 466
#define TODAY_CENTER_X 233
#define TODAY_CENTER_Y 233

#define TODAY_RING_RADIUS 213
#define TODAY_RING_WIDTH 12
#define TODAY_RING_SIZE (TODAY_RING_RADIUS * 2)
#define TODAY_ARC_START 140
#define TODAY_ARC_END 400

#define TODAY_TICK_COUNT 24
#define TODAY_TICK_STEP_DEG 15.0
#define TODAY_TICK_INNER_RADIUS 196
#define TODAY_TICK_OUTER_RADIUS 203

#define TODAY_BASELINE_DATE 90
#define TODAY_BASELINE_LUNAR 110
#define TODAY_BASELINE_CLOCK 198
#define TODAY_BASELINE_CONDITION 262
#define TODAY_BASELINE_RANGE 285
#define TODAY_BASELINE_STATUS 304
#define TODAY_BASELINE_LABEL 340
#define TODAY_BASELINE_VALUE 366

#define TODAY_COL_LEFT 128
#define TODAY_COL_CENTER 233
#define TODAY_COL_RIGHT 338

#define TODAY_DATE_WIDTH 200
#define TODAY_LUNAR_WIDTH 250
#define TODAY_CONDITION_MAX_WIDTH 300
#define TODAY_RANGE_WIDTH 300
#define TODAY_STATUS_WIDTH 320
#define TODAY_COLUMN_LABEL_WIDTH 88
#define TODAY_HUMIDITY_WIDTH 88
#define TODAY_TEMPERATURE_WIDTH 96
#define TODAY_WIND_WIDTH 84
#define TODAY_ICON_GAP 6
#define TODAY_CLOCK_CENTER_WITH_SECONDS 210
#define TODAY_CLOCK_CENTER_ONLY 233

LV_FONT_DECLARE(today_clock_98)
LV_FONT_DECLARE(today_seconds_26)
LV_FONT_DECLARE(today_value_24)
LV_FONT_DECLARE(today_value_19)
LV_FONT_DECLARE(today_value_17)
LV_FONT_DECLARE(today_small_14)
LV_FONT_DECLARE(today_small_12)
LV_FONT_DECLARE(today_weather_28)

typedef struct {
    char clock[8];
    char seconds[8];
    char date[64];
    char lunar[96];
    char condition_line[160];
    char icon[8];
    char temperature[24];
    char range[64];
    char humidity[24];
    char wind[32];
    char status[96];
    int progress;
    int hour;
    today_icon_t icon_id;
    today_clock_style_t style;
    bool show_weather;
    bool show_seconds;
    bool show_lunar;
    bool has_last;
} today_view_cache_t;

struct today_view {
    lv_obj_t *container;
    lv_obj_t *arc;
    lv_obj_t *ticks[TODAY_TICK_COUNT];
    lv_point_precise_t tick_points[TODAY_TICK_COUNT][2];
    lv_obj_t *sep_left;
    lv_obj_t *sep_right;
    lv_obj_t *date;
    lv_obj_t *lunar;
    lv_obj_t *clock;
    lv_obj_t *seconds;
    lv_obj_t *weather_icon;
    lv_obj_t *condition;
    lv_obj_t *range;
    lv_obj_t *status;
    lv_obj_t *label_humidity;
    lv_obj_t *label_current;
    lv_obj_t *label_wind;
    lv_obj_t *value_humidity;
    lv_obj_t *value_temperature;
    lv_obj_t *value_wind;
    today_language_t language;
    today_view_cache_t cache;
    unsigned object_count;
};

static int32_t today_baseline_top(const lv_font_t *font, int32_t baseline)
{
    return baseline - (font->line_height - font->base_line);
}

static void today_set_hidden(lv_obj_t *obj, bool hidden)
{
    if (obj == NULL) {
        return;
    }
    bool is_hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (hidden && !is_hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (!hidden && is_hidden) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static bool today_update_text(lv_obj_t *label, char *cache, size_t cache_size,
                              const char *text)
{
    if (text == NULL) {
        text = "";
    }
    if (strcmp(cache, text) == 0) {
        return false;
    }
    (void)snprintf(cache, cache_size, "%s", text);
    lv_label_set_text(label, text);
    return true;
}

static lv_obj_t *today_create_label(today_view_t *view, lv_obj_t *parent,
                                    const lv_font_t *font, uint32_t color,
                                    const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    if (label == NULL) {
        return NULL;
    }
    view->object_count += 1;
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text != NULL ? text : "");
    return label;
}

static lv_obj_t *today_create_fixed_label(today_view_t *view, lv_obj_t *parent,
                                          const lv_font_t *font, uint32_t color,
                                          int32_t center_x, int32_t width,
                                          int32_t baseline, const char *text)
{
    lv_obj_t *label = today_create_label(view, parent, font, color, text);
    if (label == NULL) {
        return NULL;
    }
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(label, width);
    lv_obj_set_height(label, font->line_height);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(label, center_x - width / 2,
                   today_baseline_top(font, baseline));
    return label;
}

static lv_obj_t *today_create_container(today_view_t *view, lv_obj_t *root)
{
    lv_obj_t *container = lv_obj_create(root);
    if (container == NULL) {
        return NULL;
    }
    view->object_count += 1;
    lv_obj_remove_style_all(container);
    lv_obj_set_pos(container, 0, 0);
    lv_obj_set_size(container, TODAY_SCREEN_SIZE, TODAY_SCREEN_SIZE);
    lv_obj_remove_flag(container, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(container, LV_OBJ_FLAG_SCROLLABLE);
    return container;
}

static lv_obj_t *today_create_arc(today_view_t *view, lv_obj_t *parent)
{
    lv_obj_t *arc = lv_arc_create(parent);
    if (arc == NULL) {
        return NULL;
    }
    view->object_count += 1;
    lv_obj_set_pos(arc, (TODAY_SCREEN_SIZE - TODAY_RING_SIZE) / 2,
                   (TODAY_SCREEN_SIZE - TODAY_RING_SIZE) / 2);
    lv_obj_set_size(arc, TODAY_RING_SIZE, TODAY_RING_SIZE);
    lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL);
    lv_arc_set_rotation(arc, 0);
    lv_arc_set_bg_angles(arc, TODAY_ARC_START, TODAY_ARC_END);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_set_style_arc_width(arc, TODAY_RING_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, TODAY_RING_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    return arc;
}

static bool today_create_ticks(today_view_t *view, lv_obj_t *parent)
{
    for (int i = 0; i < TODAY_TICK_COUNT; ++i) {
        double angle = (double)i * TODAY_TICK_STEP_DEG * TODAY_PI / 180.0;
        double cosine = cos(angle);
        double sine = sin(angle);
        int32_t x1 = (int32_t)lround(cosine * TODAY_TICK_INNER_RADIUS);
        int32_t y1 = (int32_t)lround(sine * TODAY_TICK_INNER_RADIUS);
        int32_t x2 = (int32_t)lround(cosine * TODAY_TICK_OUTER_RADIUS);
        int32_t y2 = (int32_t)lround(sine * TODAY_TICK_OUTER_RADIUS);
        int32_t min_x = x1 < x2 ? x1 : x2;
        int32_t min_y = y1 < y2 ? y1 : y2;
        int32_t max_x = x1 > x2 ? x1 : x2;
        int32_t max_y = y1 > y2 ? y1 : y2;

        lv_obj_t *line = lv_line_create(parent);
        if (line == NULL) {
            return false;
        }
        view->object_count += 1;
        lv_point_precise_t *points = view->tick_points[i];
        points[0].x = x1 - min_x + 1;
        points[0].y = y1 - min_y + 1;
        points[1].x = x2 - min_x + 1;
        points[1].y = y2 - min_y + 1;
        lv_line_set_points(line, points, 2);
        lv_obj_set_size(line, max_x - min_x + 3, max_y - min_y + 3);
        lv_obj_set_pos(line, TODAY_CENTER_X + min_x - 1,
                       TODAY_CENTER_Y + min_y - 1);
        lv_obj_set_style_line_width(line, 1, 0);
        lv_obj_set_style_line_rounded(line, true, 0);
        lv_obj_set_style_line_color(line, lv_color_hex(0x0E2233), 0);
        lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
        view->ticks[i] = line;
    }
    return true;
}

static lv_obj_t *today_create_separator(today_view_t *view, lv_obj_t *parent,
                                        int32_t x)
{
    lv_obj_t *separator = lv_obj_create(parent);
    if (separator == NULL) {
        return NULL;
    }
    view->object_count += 1;
    lv_obj_remove_style_all(separator);
    lv_obj_set_pos(separator, x, 330);
    lv_obj_set_size(separator, 1, 48);
    lv_obj_set_style_bg_color(separator, lv_color_hex(0x8798A6), 0);
    lv_obj_set_style_bg_opa(separator, LV_OPA_40, 0);
    lv_obj_remove_flag(separator, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(separator, LV_OBJ_FLAG_SCROLLABLE);
    return separator;
}

static void today_view_apply_palette(today_view_t *view,
                                     today_clock_style_t style)
{
    const today_style_palette_t *palette = today_style_palette(style);
    if (palette == NULL) {
        return;
    }
    lv_obj_set_style_text_color(view->date, lv_color_hex(palette->secondary), 0);
    lv_obj_set_style_text_color(view->lunar, lv_color_hex(palette->muted), 0);
    lv_obj_set_style_text_color(view->clock, lv_color_hex(palette->text), 0);
    lv_obj_set_style_text_color(view->seconds, lv_color_hex(palette->accent), 0);
    lv_obj_set_style_text_color(view->condition, lv_color_hex(palette->text), 0);
    lv_obj_set_style_text_color(view->range, lv_color_hex(palette->secondary),
                                0);
    lv_obj_set_style_text_color(view->status, lv_color_hex(palette->warning),
                                0);
    lv_obj_set_style_text_color(view->label_humidity,
                                lv_color_hex(palette->muted), 0);
    lv_obj_set_style_text_color(view->label_current, lv_color_hex(palette->muted),
                                0);
    lv_obj_set_style_text_color(view->label_wind, lv_color_hex(palette->muted),
                                0);
    lv_obj_set_style_text_color(view->value_humidity,
                                lv_color_hex(palette->text), 0);
    lv_obj_set_style_text_color(view->value_temperature,
                                lv_color_hex(palette->text), 0);
    lv_obj_set_style_text_color(view->value_wind, lv_color_hex(palette->text),
                                0);
    lv_obj_set_style_arc_color(view->arc, lv_color_hex(palette->ring_track),
                               LV_PART_MAIN);
    lv_obj_set_style_arc_color(view->arc, lv_color_hex(palette->ring_progress),
                               LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(view->sep_left, lv_color_hex(palette->muted), 0);
    lv_obj_set_style_bg_color(view->sep_right, lv_color_hex(palette->muted), 0);
}

static void today_view_update_ticks(today_view_t *view, int hour,
                                    today_clock_style_t style)
{
    const today_style_palette_t *palette = today_style_palette(style);
    if (palette == NULL) {
        return;
    }
    for (int i = 0; i < TODAY_TICK_COUNT; ++i) {
        bool active = hour >= 0
                      && (i == hour || i == (hour + 1) % TODAY_TICK_COUNT);
        lv_obj_set_style_line_color(
            view->ticks[i],
            lv_color_hex(active ? palette->accent : palette->ring_track), 0);
    }
}

static int today_parse_hour(const char *clock)
{
    if (clock == NULL || clock[0] < '0' || clock[0] > '9' || clock[1] < '0'
        || clock[1] > '9' || clock[2] != ':') {
        return -1;
    }
    int hour = (clock[0] - '0') * 10 + (clock[1] - '0');
    return hour >= 0 && hour <= 23 ? hour : -1;
}

static uint32_t today_icon_codepoint(today_icon_t icon)
{
    switch (icon) {
    case TODAY_ICON_CLEAR:
        return 0xF00Du;
    case TODAY_ICON_PARTLY_CLOUDY:
        return 0xF002u;
    case TODAY_ICON_CLOUDY:
        return 0xF013u;
    case TODAY_ICON_OVERCAST:
        return 0xF041u;
    case TODAY_ICON_RAIN:
        return 0xF019u;
    case TODAY_ICON_SHOWER:
        return 0xF01Au;
    case TODAY_ICON_SNOW:
        return 0xF01Bu;
    case TODAY_ICON_SLEET:
        return 0xF0B5u;
    case TODAY_ICON_FOG:
        return 0xF014u;
    case TODAY_ICON_HAZE:
        return 0xF0B6u;
    case TODAY_ICON_WINDY:
        return 0xF021u;
    case TODAY_ICON_THUNDERSTORM:
        return 0xF01Eu;
    case TODAY_ICON_PLACEHOLDER:
    case TODAY_ICON_UNKNOWN:
    default:
        return 0xF07Bu;
    }
}

static void today_icon_utf8(today_icon_t icon, char out[4])
{
    uint32_t codepoint = today_icon_codepoint(icon);
    out[0] = (char)(0xE0u | (codepoint >> 12));
    out[1] = (char)(0x80u | ((codepoint >> 6) & 0x3Fu));
    out[2] = (char)(0x80u | (codepoint & 0x3Fu));
    out[3] = '\0';
}

static uint32_t today_icon_color(const today_style_palette_t *palette,
                                 today_icon_t icon)
{
    switch (icon) {
    case TODAY_ICON_CLEAR:
    case TODAY_ICON_PARTLY_CLOUDY:
        return palette->icon_sun;
    case TODAY_ICON_PLACEHOLDER:
    case TODAY_ICON_UNKNOWN:
        return palette->muted;
    default:
        return palette->icon_cloud;
    }
}

static void today_layout_clock(today_view_t *view,
                               const today_view_model_t *model)
{
    lv_obj_update_layout(view->clock);
    int32_t clock_width = lv_obj_get_width(view->clock);
    int32_t center_x = model->show_seconds
                           ? TODAY_CLOCK_CENTER_WITH_SECONDS
                           : TODAY_CLOCK_CENTER_ONLY;
    int32_t clock_x = center_x - clock_width / 2;
    lv_obj_set_pos(view->clock, clock_x,
                   today_baseline_top(&today_clock_98,
                                      TODAY_BASELINE_CLOCK));
    if (model->show_seconds) {
        lv_obj_update_layout(view->seconds);
        lv_obj_set_pos(view->seconds, clock_x + clock_width,
                       today_baseline_top(&today_seconds_26,
                                          TODAY_BASELINE_CLOCK));
    }
}

static void today_layout_weather_row(today_view_t *view,
                                     const today_view_model_t *model)
{
    lv_point_t condition_size = {0, 0};
    lv_text_get_size(&condition_size, model->condition_line, &today_small_14,
                     0, 0, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    int32_t condition_width = condition_size.x;
    if (condition_width > TODAY_CONDITION_MAX_WIDTH) {
        condition_width = TODAY_CONDITION_MAX_WIDTH;
        lv_label_set_long_mode(view->condition, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(view->condition, condition_width);
    } else {
        lv_label_set_long_mode(view->condition, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_width(view->condition, LV_SIZE_CONTENT);
    }
    lv_obj_set_height(view->condition, today_small_14.line_height);

    char icon_text[4];
    today_icon_utf8(model->icon, icon_text);
    lv_point_t icon_size = {0, 0};
    lv_text_get_size(&icon_size, icon_text, &today_weather_28, 0, 0,
                     LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    int32_t icon_width = icon_size.x > 0 ? icon_size.x
                                         : today_weather_28.line_height;
    int32_t total = icon_width + TODAY_ICON_GAP + condition_width;
    int32_t start_x = TODAY_CENTER_X - total / 2;
    int32_t condition_top = today_baseline_top(&today_small_14,
                                               TODAY_BASELINE_CONDITION);
    int32_t icon_top = condition_top
                       + (today_small_14.line_height
                          - today_weather_28.line_height) / 2;
    lv_obj_set_pos(view->weather_icon, start_x, icon_top);
    lv_obj_set_pos(view->condition, start_x + icon_width + TODAY_ICON_GAP,
                   condition_top);
}

static void today_set_column_labels(today_view_t *view,
                                    today_language_t language)
{
    bool english = language == TODAY_LANG_EN_US;
    lv_label_set_text(view->label_humidity, english ? "Humidity" : "湿度");
    lv_label_set_text(view->label_current, english ? "Now" : "当前");
    lv_label_set_text(view->label_wind, english ? "Wind" : "风速");
}

void today_view_set_language(today_view_t *view, today_language_t language)
{
    if (view == NULL || view->language == language) {
        return;
    }
    view->language = language;
    today_set_column_labels(view, language);
}

void today_view_apply(today_view_t *view, const today_view_model_t *model)
{
    if (view == NULL || model == NULL) {
        return;
    }
    bool first = !view->cache.has_last;
    bool style_changed = first || view->cache.style != model->style;
    if (style_changed) {
        view->cache.style = model->style;
        today_view_apply_palette(view, model->style);
    }

    int hour = today_parse_hour(model->clock);
    if (style_changed || view->cache.hour != hour) {
        today_view_update_ticks(view, hour, model->style);
        view->cache.hour = hour;
    }

    bool previous_weather = !first && view->cache.show_weather;
    bool previous_seconds = !first && view->cache.show_seconds;

    today_set_hidden(view->arc, !model->show_ring);
    for (int i = 0; i < TODAY_TICK_COUNT; ++i) {
        today_set_hidden(view->ticks[i], !model->show_ticks);
    }
    today_set_hidden(view->seconds,
                     !model->show_seconds || model->seconds[0] == '\0');
    today_set_hidden(view->lunar,
                     !model->show_lunar || model->lunar[0] == '\0');
    bool weather_visible = model->show_weather;
    today_set_hidden(view->weather_icon, !weather_visible);
    today_set_hidden(view->condition, !weather_visible);
    today_set_hidden(view->range, !weather_visible);
    today_set_hidden(view->status,
                     !weather_visible || model->status[0] == '\0');
    today_set_hidden(view->sep_left, !weather_visible);
    today_set_hidden(view->sep_right, !weather_visible);
    today_set_hidden(view->label_humidity, !weather_visible);
    today_set_hidden(view->label_current, !weather_visible);
    today_set_hidden(view->label_wind, !weather_visible);
    today_set_hidden(view->value_humidity, !weather_visible);
    today_set_hidden(view->value_temperature, !weather_visible);
    today_set_hidden(view->value_wind, !weather_visible);

    (void)today_update_text(view->date, view->cache.date,
                            sizeof view->cache.date, model->date);
    (void)today_update_text(view->lunar, view->cache.lunar,
                            sizeof view->cache.lunar, model->lunar);

    bool clock_changed = today_update_text(view->clock, view->cache.clock,
                                           sizeof view->cache.clock,
                                           model->clock);
    bool seconds_changed = today_update_text(view->seconds, view->cache.seconds,
                                             sizeof view->cache.seconds,
                                             model->seconds);
    if (first || style_changed || clock_changed || seconds_changed
        || model->show_seconds != previous_seconds) {
        today_layout_clock(view, model);
    }

    char icon_text[4];
    today_icon_utf8(model->icon, icon_text);
    bool icon_changed = today_update_text(view->weather_icon, view->cache.icon,
                                          sizeof view->cache.icon, icon_text);
    bool condition_changed = today_update_text(
        view->condition, view->cache.condition_line,
        sizeof view->cache.condition_line, model->condition_line);
    if (first || style_changed || view->cache.icon_id != model->icon) {
        const today_style_palette_t *palette =
            today_style_palette(model->style);
        lv_obj_set_style_text_color(
            view->weather_icon,
            lv_color_hex(today_icon_color(palette, model->icon)), 0);
        view->cache.icon_id = model->icon;
    }
    if (model->show_weather
        && (first || style_changed || icon_changed || condition_changed
            || model->show_weather != previous_weather)) {
        today_layout_weather_row(view, model);
    }

    (void)today_update_text(view->range, view->cache.range,
                            sizeof view->cache.range, model->range);
    (void)today_update_text(view->status, view->cache.status,
                            sizeof view->cache.status, model->status);
    (void)today_update_text(view->value_humidity, view->cache.humidity,
                            sizeof view->cache.humidity, model->humidity);
    (void)today_update_text(view->value_temperature, view->cache.temperature,
                            sizeof view->cache.temperature,
                            model->temperature);
    (void)today_update_text(view->value_wind, view->cache.wind,
                            sizeof view->cache.wind, model->wind);

    if (first || view->cache.progress != model->progress) {
        lv_arc_set_value(view->arc, model->progress);
        view->cache.progress = model->progress;
    }
    view->cache.show_weather = model->show_weather;
    view->cache.show_seconds = model->show_seconds;
    view->cache.show_lunar = model->show_lunar;
    view->cache.has_last = true;
}

unsigned today_view_object_count(const today_view_t *view)
{
    return view != NULL ? view->object_count : 0;
}

today_view_t *today_view_create(lv_obj_t *root)
{
    if (root == NULL) {
        return NULL;
    }
    today_view_t *view = calloc(1, sizeof *view);
    if (view == NULL) {
        return NULL;
    }
    view->language = TODAY_LANG_ZH_CN;
    const today_style_palette_t *palette =
        today_style_palette(TODAY_CLOCK_CLASSIC);

    view->container = today_create_container(view, root);
    if (view->container == NULL) {
        goto fail;
    }
    view->arc = today_create_arc(view, view->container);
    if (view->arc == NULL || !today_create_ticks(view, view->container)) {
        goto fail;
    }
    view->sep_left = today_create_separator(view, view->container, 180);
    view->sep_right = today_create_separator(view, view->container, 286);
    if (view->sep_left == NULL || view->sep_right == NULL) {
        goto fail;
    }
    view->date = today_create_fixed_label(
        view, view->container, &today_small_14, palette->secondary,
        TODAY_CENTER_X, TODAY_DATE_WIDTH, TODAY_BASELINE_DATE, "");
    view->lunar = today_create_fixed_label(
        view, view->container, &today_small_12, palette->muted,
        TODAY_CENTER_X, TODAY_LUNAR_WIDTH, TODAY_BASELINE_LUNAR, "");
    view->clock = today_create_label(view, view->container, &today_clock_98,
                                     palette->text, "--:--");
    view->seconds = today_create_label(view, view->container, &today_seconds_26,
                                       palette->accent, "");
    view->weather_icon = today_create_label(view, view->container,
                                            &today_weather_28, palette->muted,
                                            "");
    view->condition = today_create_label(view, view->container,
                                         &today_small_14, palette->text, "");
    view->range = today_create_fixed_label(
        view, view->container, &today_small_12, palette->secondary,
        TODAY_CENTER_X, TODAY_RANGE_WIDTH, TODAY_BASELINE_RANGE, "");
    view->status = today_create_fixed_label(
        view, view->container, &today_small_12, palette->warning,
        TODAY_CENTER_X, TODAY_STATUS_WIDTH, TODAY_BASELINE_STATUS, "");
    view->label_humidity = today_create_fixed_label(
        view, view->container, &today_small_12, palette->muted,
        TODAY_COL_LEFT, TODAY_COLUMN_LABEL_WIDTH, TODAY_BASELINE_LABEL, "湿度");
    view->label_current = today_create_fixed_label(
        view, view->container, &today_small_12, palette->muted,
        TODAY_COL_CENTER, TODAY_COLUMN_LABEL_WIDTH, TODAY_BASELINE_LABEL,
        "当前");
    view->label_wind = today_create_fixed_label(
        view, view->container, &today_small_12, palette->muted,
        TODAY_COL_RIGHT, TODAY_COLUMN_LABEL_WIDTH, TODAY_BASELINE_LABEL, "风速");
    view->value_humidity = today_create_fixed_label(
        view, view->container, &today_value_19, palette->text,
        TODAY_COL_LEFT, TODAY_HUMIDITY_WIDTH, TODAY_BASELINE_VALUE, "--");
    view->value_temperature = today_create_fixed_label(
        view, view->container, &today_value_24, palette->text,
        TODAY_COL_CENTER, TODAY_TEMPERATURE_WIDTH, TODAY_BASELINE_VALUE, "--");
    view->value_wind = today_create_fixed_label(
        view, view->container, &today_value_17, palette->text,
        TODAY_COL_RIGHT, TODAY_WIND_WIDTH, TODAY_BASELINE_VALUE, "--");
    if (view->date == NULL || view->lunar == NULL || view->clock == NULL
        || view->seconds == NULL || view->weather_icon == NULL
        || view->condition == NULL || view->range == NULL
        || view->status == NULL || view->label_humidity == NULL
        || view->label_current == NULL || view->label_wind == NULL
        || view->value_humidity == NULL || view->value_temperature == NULL
        || view->value_wind == NULL) {
        goto fail;
    }
    today_view_apply_palette(view, TODAY_CLOCK_CLASSIC);
    return view;

fail:
    today_view_destroy(view);
    return NULL;
}

void today_view_destroy(today_view_t *view)
{
    if (view == NULL) {
        return;
    }
    if (view->container != NULL) {
        lv_obj_delete(view->container);
    }
    free(view);
}
