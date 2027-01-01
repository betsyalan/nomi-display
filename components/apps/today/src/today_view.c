#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "today_layout.h"
#include "today_model.h"
#include "today_view.h"

#define TODAY_PI 3.14159265358979323846

#define TODAY_RING_RADIUS 213
#define TODAY_RING_WIDTH 12
#define TODAY_RING_SIZE (TODAY_RING_RADIUS * 2)
#define TODAY_ARC_START 140
#define TODAY_ARC_END 400

#define TODAY_TICK_COUNT 24
#define TODAY_TICK_STEP_DEG 15.0
#define TODAY_TICK_INNER_RADIUS 196
#define TODAY_TICK_OUTER_RADIUS 203

#define TODAY_SCREEN_SIZE TODAY_LAYOUT_SCREEN_SIZE
#define TODAY_CENTER_X TODAY_LAYOUT_CENTER_X
#define TODAY_CENTER_Y TODAY_LAYOUT_CENTER_Y

#define TODAY_BASELINE_DATE TODAY_LAYOUT_BASELINE_DATE
#define TODAY_BASELINE_LUNAR TODAY_LAYOUT_BASELINE_LUNAR
#define TODAY_BASELINE_CLOCK TODAY_LAYOUT_BASELINE_CLOCK
#define TODAY_BASELINE_CONDITION TODAY_LAYOUT_BASELINE_CONDITION
#define TODAY_BASELINE_RANGE TODAY_LAYOUT_BASELINE_RANGE
#define TODAY_BASELINE_STATUS TODAY_LAYOUT_BASELINE_STATUS
#define TODAY_BASELINE_LABEL TODAY_LAYOUT_BASELINE_LABEL
#define TODAY_BASELINE_VALUE TODAY_LAYOUT_BASELINE_VALUE

#define TODAY_COL_LEFT TODAY_LAYOUT_COL_LEFT
#define TODAY_COL_CENTER TODAY_LAYOUT_COL_CENTER
#define TODAY_COL_RIGHT TODAY_LAYOUT_COL_RIGHT

#define TODAY_DATE_WIDTH TODAY_LAYOUT_DATE_WIDTH
#define TODAY_LUNAR_WIDTH TODAY_LAYOUT_LUNAR_WIDTH
#define TODAY_LUNAR_WIDTH_EN TODAY_LAYOUT_LUNAR_WIDTH_EN
#define TODAY_CONDITION_MAX_WIDTH TODAY_LAYOUT_CONDITION_MAX_WIDTH
#define TODAY_RANGE_WIDTH TODAY_LAYOUT_RANGE_WIDTH
#define TODAY_STATUS_WIDTH TODAY_LAYOUT_STATUS_WIDTH
#define TODAY_LABEL_WIDTH_LEFT TODAY_LAYOUT_LABEL_WIDTH_LEFT
#define TODAY_LABEL_WIDTH_CENTER TODAY_LAYOUT_LABEL_WIDTH_CENTER
#define TODAY_LABEL_WIDTH_RIGHT TODAY_LAYOUT_LABEL_WIDTH_RIGHT
#define TODAY_HUMIDITY_WIDTH TODAY_LAYOUT_HUMIDITY_WIDTH
#define TODAY_TEMPERATURE_WIDTH TODAY_LAYOUT_TEMPERATURE_WIDTH
#define TODAY_WIND_WIDTH TODAY_LAYOUT_WIND_WIDTH
#define TODAY_ICON_GAP TODAY_LAYOUT_ICON_GAP
#define TODAY_WEATHER_ICON_SIZE TODAY_LAYOUT_ICON_SIZE
#define TODAY_CLOCK_CENTER_WITH_SECONDS 210
#define TODAY_CLOCK_CENTER_ONLY 233
#define TODAY_SEPARATOR_Y TODAY_LAYOUT_SEPARATOR_Y
#define TODAY_SEPARATOR_HEIGHT TODAY_LAYOUT_SEPARATOR_HEIGHT

LV_FONT_DECLARE(today_clock_98)
LV_FONT_DECLARE(today_seconds_26)
LV_FONT_DECLARE(today_value_34)
LV_FONT_DECLARE(today_value_24)
LV_FONT_DECLARE(today_value_21)
LV_FONT_DECLARE(today_small_22)
LV_FONT_DECLARE(today_small_20)
LV_FONT_DECLARE(today_small_16)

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
    char humidity_label[24];
    char wind_label[24];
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
    lv_obj_set_pos(separator, x, TODAY_SEPARATOR_Y);
    lv_obj_set_size(separator, 1, TODAY_SEPARATOR_HEIGHT);
    lv_obj_set_style_bg_color(separator, lv_color_hex(0x8798A6), 0);
    lv_obj_set_style_bg_opa(separator, LV_OPA_50, 0);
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

typedef enum {
    TODAY_ICON_ROLE_SUN = 0,
    TODAY_ICON_ROLE_CLOUD,
    TODAY_ICON_ROLE_ACCENT,
    TODAY_ICON_ROLE_WARNING,
    TODAY_ICON_ROLE_TEXT,
    TODAY_ICON_ROLE_MUTED,
} today_icon_role_t;

#define TODAY_ICON_CIRCLE (-1)
#define TODAY_ARRAY_LEN(array) (sizeof(array) / sizeof((array)[0]))

typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
    int16_t radius;
    uint8_t role;
} today_icon_shape_t;

typedef struct {
    int16_t x1;
    int16_t y1;
    int16_t x2;
    int16_t y2;
    uint8_t width;
    uint8_t role;
} today_icon_line_t;

typedef struct {
    const today_icon_shape_t *shapes;
    size_t shape_count;
    const today_icon_line_t *lines;
    size_t line_count;
} today_icon_art_t;

#define TODAY_ICON_ART(shapes) \
    { (shapes), TODAY_ARRAY_LEN(shapes), NULL, 0 }
#define TODAY_ICON_ART_LINES(shapes, lines) \
    { (shapes), TODAY_ARRAY_LEN(shapes), (lines), TODAY_ARRAY_LEN(lines) }

/* Icon shapes live in a 44x44 slot. Cloud silhouettes follow the legacy
   dotii-display Today icon proportions (34x17 body + 16px bump) so the
   weather artwork stays crisp and multi-colored without an icon font. */
static const today_icon_shape_t s_icon_cloud_shapes[] = {
    {13, 9, 16, 16, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 17, 34, 17, 8, TODAY_ICON_ROLE_CLOUD},
};
static const today_icon_shape_t s_icon_placeholder_shapes[] = {
    {13, 9, 16, 16, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_MUTED},
    {5, 17, 34, 17, 8, TODAY_ICON_ROLE_MUTED},
};
static const today_icon_line_t s_icon_placeholder_lines[] = {
    {8, 8, 36, 36, 3, TODAY_ICON_ROLE_MUTED},
};
static const today_icon_shape_t s_icon_clear_shapes[] = {
    {7, 7, 30, 30, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_SUN},
};
static const today_icon_shape_t s_icon_partly_shapes[] = {
    {4, 2, 18, 18, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_SUN},
    {15, 11, 14, 14, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {9, 18, 30, 15, 7, TODAY_ICON_ROLE_CLOUD},
};
static const today_icon_shape_t s_icon_overcast_shapes[] = {
    {17, 4, 13, 13, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_MUTED},
    {11, 11, 28, 14, 7, TODAY_ICON_ROLE_MUTED},
    {11, 15, 14, 14, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {3, 22, 32, 15, 7, TODAY_ICON_ROLE_CLOUD},
};
static const today_icon_shape_t s_icon_rain_shapes[] = {
    {13, 6, 15, 15, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 13, 34, 16, 8, TODAY_ICON_ROLE_CLOUD},
    {13, 29, 4, 10, 2, TODAY_ICON_ROLE_ACCENT},
    {27, 29, 4, 10, 2, TODAY_ICON_ROLE_ACCENT},
};
static const today_icon_shape_t s_icon_shower_shapes[] = {
    {13, 5, 15, 15, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 12, 34, 16, 8, TODAY_ICON_ROLE_CLOUD},
    {10, 29, 4, 8, 2, TODAY_ICON_ROLE_ACCENT},
    {20, 30, 4, 8, 2, TODAY_ICON_ROLE_ACCENT},
    {30, 29, 4, 8, 2, TODAY_ICON_ROLE_ACCENT},
};
static const today_icon_shape_t s_icon_snow_shapes[] = {
    {13, 6, 15, 15, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 13, 34, 16, 8, TODAY_ICON_ROLE_CLOUD},
    {11, 29, 7, 7, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_TEXT},
    {26, 29, 7, 7, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_TEXT},
};
static const today_icon_shape_t s_icon_sleet_shapes[] = {
    {13, 6, 15, 15, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 13, 34, 16, 8, TODAY_ICON_ROLE_CLOUD},
    {13, 29, 4, 10, 2, TODAY_ICON_ROLE_ACCENT},
    {26, 29, 7, 7, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_TEXT},
};
static const today_icon_shape_t s_icon_fog_shapes[] = {
    {9, 9, 28, 5, 2, TODAY_ICON_ROLE_MUTED},
    {13, 19, 28, 5, 2, TODAY_ICON_ROLE_MUTED},
    {7, 29, 28, 5, 2, TODAY_ICON_ROLE_MUTED},
};
static const today_icon_shape_t s_icon_haze_shapes[] = {
    {9, 11, 30, 5, 2, TODAY_ICON_ROLE_MUTED},
    {13, 21, 24, 5, 2, TODAY_ICON_ROLE_MUTED},
    {33, 28, 4, 4, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {28, 34, 4, 4, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {35, 35, 4, 4, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
};
static const today_icon_shape_t s_icon_windy_shapes[] = {
    {9, 11, 28, 4, 2, TODAY_ICON_ROLE_ACCENT},
    {14, 19, 22, 4, 2, TODAY_ICON_ROLE_ACCENT},
    {8, 27, 26, 4, 2, TODAY_ICON_ROLE_ACCENT},
};
static const today_icon_shape_t s_icon_storm_shapes[] = {
    {13, 4, 15, 15, TODAY_ICON_CIRCLE, TODAY_ICON_ROLE_CLOUD},
    {5, 11, 34, 16, 8, TODAY_ICON_ROLE_CLOUD},
    {20, 26, 7, 14, 3, TODAY_ICON_ROLE_WARNING},
};

static const today_icon_art_t s_icon_art[] = {
    [TODAY_ICON_PLACEHOLDER] =
        TODAY_ICON_ART_LINES(s_icon_placeholder_shapes,
                             s_icon_placeholder_lines),
    [TODAY_ICON_CLEAR] = TODAY_ICON_ART(s_icon_clear_shapes),
    [TODAY_ICON_PARTLY_CLOUDY] = TODAY_ICON_ART(s_icon_partly_shapes),
    [TODAY_ICON_CLOUDY] = TODAY_ICON_ART(s_icon_cloud_shapes),
    [TODAY_ICON_OVERCAST] = TODAY_ICON_ART(s_icon_overcast_shapes),
    [TODAY_ICON_RAIN] = TODAY_ICON_ART(s_icon_rain_shapes),
    [TODAY_ICON_SHOWER] = TODAY_ICON_ART(s_icon_shower_shapes),
    [TODAY_ICON_SNOW] = TODAY_ICON_ART(s_icon_snow_shapes),
    [TODAY_ICON_SLEET] = TODAY_ICON_ART(s_icon_sleet_shapes),
    [TODAY_ICON_FOG] = TODAY_ICON_ART(s_icon_fog_shapes),
    [TODAY_ICON_HAZE] = TODAY_ICON_ART(s_icon_haze_shapes),
    [TODAY_ICON_WINDY] = TODAY_ICON_ART(s_icon_windy_shapes),
    [TODAY_ICON_THUNDERSTORM] = TODAY_ICON_ART(s_icon_storm_shapes),
    [TODAY_ICON_UNKNOWN] =
        TODAY_ICON_ART_LINES(s_icon_placeholder_shapes,
                             s_icon_placeholder_lines),
};

static lv_color_t today_icon_role_color(const today_style_palette_t *palette,
                                        uint8_t role)
{
    switch ((today_icon_role_t)role) {
    case TODAY_ICON_ROLE_SUN:
        return lv_color_hex(palette->icon_sun);
    case TODAY_ICON_ROLE_CLOUD:
        return lv_color_hex(palette->icon_cloud);
    case TODAY_ICON_ROLE_ACCENT:
        return lv_color_hex(palette->accent);
    case TODAY_ICON_ROLE_WARNING:
        return lv_color_hex(palette->warning);
    case TODAY_ICON_ROLE_TEXT:
        return lv_color_hex(palette->text);
    case TODAY_ICON_ROLE_MUTED:
    default:
        return lv_color_hex(palette->muted);
    }
}

static void today_weather_icon_draw_cb(lv_event_t *event)
{
    today_view_t *view = lv_event_get_user_data(event);
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    if (view == NULL || obj == NULL || layer == NULL) {
        return;
    }
    today_icon_t icon = view->cache.icon_id;
    if (icon < TODAY_ICON_PLACEHOLDER || icon > TODAY_ICON_UNKNOWN) {
        icon = TODAY_ICON_PLACEHOLDER;
    }
    const today_icon_art_t *art = &s_icon_art[icon];
    const today_style_palette_t *palette =
        today_style_palette(view->cache.style);
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    for (size_t i = 0; i < art->shape_count; ++i) {
        const today_icon_shape_t *shape = &art->shapes[i];
        lv_area_t area = {
            .x1 = coords.x1 + shape->x,
            .y1 = coords.y1 + shape->y,
            .x2 = coords.x1 + shape->x + shape->w - 1,
            .y2 = coords.y1 + shape->y + shape->h - 1,
        };
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.bg_color = today_icon_role_color(palette, shape->role);
        dsc.bg_opa = LV_OPA_COVER;
        dsc.radius = shape->radius < 0 ? LV_RADIUS_CIRCLE : shape->radius;
        lv_draw_rect(layer, &dsc, &area);
    }
    for (size_t i = 0; i < art->line_count; ++i) {
        const today_icon_line_t *line = &art->lines[i];
        lv_draw_line_dsc_t dsc;
        lv_draw_line_dsc_init(&dsc);
        dsc.color = today_icon_role_color(palette, line->role);
        dsc.width = line->width;
        dsc.round_start = 1;
        dsc.round_end = 1;
        dsc.p1.x = coords.x1 + line->x1;
        dsc.p1.y = coords.y1 + line->y1;
        dsc.p2.x = coords.x1 + line->x2;
        dsc.p2.y = coords.y1 + line->y2;
        lv_draw_line(layer, &dsc);
    }
}

static lv_obj_t *today_create_weather_icon(today_view_t *view,
                                           lv_obj_t *parent)
{
    lv_obj_t *canvas = lv_obj_create(parent);
    if (canvas == NULL) {
        return NULL;
    }
    view->object_count += 1;
    lv_obj_remove_style_all(canvas);
    lv_obj_set_size(canvas, TODAY_WEATHER_ICON_SIZE,
                    TODAY_WEATHER_ICON_SIZE);
    lv_obj_remove_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(canvas, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(canvas, today_weather_icon_draw_cb,
                        LV_EVENT_DRAW_MAIN, view);
    return canvas;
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
    lv_text_get_size(&condition_size, model->condition_line, &today_small_20,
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
    lv_obj_set_height(view->condition, today_small_20.line_height);

    int32_t icon_width = TODAY_WEATHER_ICON_SIZE;
    int32_t total = icon_width + TODAY_ICON_GAP + condition_width;
    int32_t start_x = TODAY_CENTER_X - total / 2;
    int32_t condition_top = today_baseline_top(&today_small_20,
                                               TODAY_BASELINE_CONDITION);
    int32_t icon_top = condition_top
                       + (today_small_20.line_height
                          - TODAY_WEATHER_ICON_SIZE) / 2
                       + 1;
    lv_obj_set_pos(view->weather_icon, start_x, icon_top);
    lv_obj_set_pos(view->condition, start_x + icon_width + TODAY_ICON_GAP,
                   condition_top);
}

static void today_set_current_label(today_view_t *view,
                                    today_language_t language)
{
    lv_label_set_text(view->label_current,
                      language == TODAY_LANG_EN_US ? "Now" : "当前");
}

void today_view_set_language(today_view_t *view, today_language_t language)
{
    if (view == NULL || view->language == language) {
        return;
    }
    view->language = language;
    today_set_current_label(view, language);
    bool english = language == TODAY_LANG_EN_US;
    const lv_font_t *lunar_font = english ? &today_small_16 : &today_small_20;
    int32_t lunar_width = english ? TODAY_LUNAR_WIDTH_EN : TODAY_LUNAR_WIDTH;
    lv_obj_set_style_text_font(view->lunar, lunar_font, 0);
    lv_obj_set_width(view->lunar, lunar_width);
    lv_obj_set_height(view->lunar, lunar_font->line_height);
    lv_obj_set_pos(view->lunar, TODAY_CENTER_X - lunar_width / 2,
                   today_baseline_top(lunar_font, TODAY_BASELINE_LUNAR));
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

    bool icon_changed = view->cache.icon_id != model->icon;
    bool condition_changed = today_update_text(
        view->condition, view->cache.condition_line,
        sizeof view->cache.condition_line, model->condition_line);
    if (icon_changed || style_changed) {
        view->cache.icon_id = model->icon;
        lv_obj_invalidate(view->weather_icon);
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
    (void)today_update_text(view->label_humidity,
                            view->cache.humidity_label,
                            sizeof view->cache.humidity_label,
                            model->humidity_label);
    (void)today_update_text(view->label_wind, view->cache.wind_label,
                            sizeof view->cache.wind_label,
                            model->wind_label);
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
    view->sep_left = today_create_separator(
        view, view->container, TODAY_LAYOUT_SEPARATOR_LEFT_X);
    view->sep_right = today_create_separator(
        view, view->container, TODAY_LAYOUT_SEPARATOR_RIGHT_X);
    if (view->sep_left == NULL || view->sep_right == NULL) {
        goto fail;
    }
    view->date = today_create_fixed_label(
        view, view->container, &today_small_22, palette->secondary,
        TODAY_CENTER_X, TODAY_DATE_WIDTH, TODAY_BASELINE_DATE, "");
    view->lunar = today_create_fixed_label(
        view, view->container, &today_small_20, palette->muted,
        TODAY_CENTER_X, TODAY_LUNAR_WIDTH, TODAY_BASELINE_LUNAR, "");
    view->clock = today_create_label(view, view->container, &today_clock_98,
                                     palette->text, "--:--");
    view->seconds = today_create_label(view, view->container, &today_seconds_26,
                                       palette->accent, "");
    view->weather_icon = today_create_weather_icon(view, view->container);
    view->condition = today_create_label(view, view->container,
                                         &today_small_20, palette->text, "");
    view->range = today_create_fixed_label(
        view, view->container, &today_small_20, palette->secondary,
        TODAY_CENTER_X, TODAY_RANGE_WIDTH, TODAY_BASELINE_RANGE, "");
    view->status = today_create_fixed_label(
        view, view->container, &today_small_20, palette->warning,
        TODAY_CENTER_X, TODAY_STATUS_WIDTH, TODAY_BASELINE_STATUS, "");
    view->label_humidity = today_create_fixed_label(
        view, view->container, &today_small_20, palette->muted,
        TODAY_COL_LEFT, TODAY_LABEL_WIDTH_LEFT, TODAY_BASELINE_LABEL,
        "湿度 %");
    view->label_current = today_create_fixed_label(
        view, view->container, &today_small_20, palette->muted,
        TODAY_COL_CENTER, TODAY_LABEL_WIDTH_CENTER, TODAY_BASELINE_LABEL,
        "当前");
    view->label_wind = today_create_fixed_label(
        view, view->container, &today_small_20, palette->muted,
        TODAY_COL_RIGHT, TODAY_LABEL_WIDTH_RIGHT, TODAY_BASELINE_LABEL,
        "风速 km/h");
    view->value_humidity = today_create_fixed_label(
        view, view->container, &today_value_24, palette->text,
        TODAY_COL_LEFT, TODAY_HUMIDITY_WIDTH, TODAY_BASELINE_VALUE, "--");
    view->value_temperature = today_create_fixed_label(
        view, view->container, &today_value_34, palette->text,
        TODAY_COL_CENTER, TODAY_TEMPERATURE_WIDTH, TODAY_BASELINE_VALUE, "--");
    view->value_wind = today_create_fixed_label(
        view, view->container, &today_value_21, palette->text,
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
