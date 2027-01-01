#include "nomi/shell_ui.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "nomi/app_shell.h"
#include "nomi/power.h"
#include "nomi/shell_control.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"
#include "nomi/ui_theme.h"
#include "nomi/ui_widgets.h"

#define SHELL_SCREEN_W 466
#define SHELL_SCREEN_H 466
#define SHELL_GESTURE_STRIP_W 32
#define SHELL_GESTURE_MIN_DX 60

typedef enum {
    SHELL_NOTICE_NONE = 0,
    SHELL_NOTICE_OPEN_FAILED,
    SHELL_NOTICE_SAVE_FAILED,
    SHELL_NOTICE_BRIGHTNESS_FAILED,
    SHELL_NOTICE_RESTART_FAILED,
    SHELL_NOTICE_POWER_OFF_FAILED,
    SHELL_NOTICE_SLEEP_FAILED,
} shell_notice_t;

typedef struct {
    bool started;
    shell_system_page_t page;
    shell_brightness_t brightness;
    shell_screen_off_t screen_off;
    shell_language_t language;
    uint32_t screen_off_seconds;
    shell_notice_t notice;
    bool dirty;
    bool pending_sleep;
    bool screen_on;
    bool wake_pending;
    bool wake_release;
    uint32_t sleep_retry_at_ms;
    app_shell_foreground_kind_t built_foreground;
    shell_system_page_t built_page;
    int gesture_side;
    int32_t gesture_start_x;
    int32_t gesture_start_y;
    lv_obj_t *page_root;
    lv_obj_t *gesture_layer;
    lv_obj_t *wake_overlay;
    shell_display_port_t display_port;
} shell_ui_t;

static const char *TAG = "nomi.shell";
static shell_ui_t s_ui;

static const char *tr(const char *zh, const char *en)
{
    return s_ui.language == SHELL_LANGUAGE_EN_US ? en : zh;
}

static const char *page_title(shell_system_page_t page)
{
    switch (page) {
    case SHELL_PAGE_CONTROL:
        return tr("控制中心", "Control Center");
    case SHELL_PAGE_SETTINGS:
        return tr("设置", "Settings");
    case SHELL_PAGE_LANGUAGE:
        return tr("语言", "Language");
    case SHELL_PAGE_SCREEN_OFF:
        return tr("自动熄屏", "Auto Screen Off");
    case SHELL_PAGE_APPS:
        return tr("应用管理", "App Management");
    case SHELL_PAGE_POWER:
        return tr("电源", "Power");
    case SHELL_PAGE_CONFIRM_RESTART:
        return tr("重启设备？", "Restart device?");
    case SHELL_PAGE_CONFIRM_SHUTDOWN:
        return tr("关闭设备？", "Power off device?");
    case SHELL_PAGE_ROOT:
    default:
        return tr("系统", "System");
    }
}

static const char *notice_text(shell_notice_t notice)
{
    switch (notice) {
    case SHELL_NOTICE_OPEN_FAILED:
        return tr("无法打开应用", "Could not open app");
    case SHELL_NOTICE_SAVE_FAILED:
        return tr("无法保存设置", "Could not save setting");
    case SHELL_NOTICE_BRIGHTNESS_FAILED:
        return tr("无法调节亮度", "Could not change brightness");
    case SHELL_NOTICE_RESTART_FAILED:
        return tr("无法重启", "Could not restart");
    case SHELL_NOTICE_POWER_OFF_FAILED:
        return tr("无法关机", "Could not power off");
    case SHELL_NOTICE_SLEEP_FAILED:
        return tr("无法熄屏", "Could not turn screen off");
    case SHELL_NOTICE_NONE:
    default:
        return NULL;
    }
}

static const char *timeout_value_label(shell_screen_off_t level)
{
    switch (level) {
    case SHELL_SCREEN_OFF_60:
        return tr("1 分钟", "1 minute");
    case SHELL_SCREEN_OFF_120:
        return tr("2 分钟", "2 minutes");
    case SHELL_SCREEN_OFF_300:
        return tr("5 分钟", "5 minutes");
    case SHELL_SCREEN_OFF_NEVER:
    default:
        return tr("关闭", "Off");
    }
}

static const char *app_name(const app_descriptor_t *descriptor)
{
    if (descriptor == NULL) {
        return "";
    }
    if (s_ui.language == SHELL_LANGUAGE_EN_US) {
        return descriptor->name_en != NULL ? descriptor->name_en
                                           : descriptor->id;
    }
    return descriptor->name_zh != NULL ? descriptor->name_zh : descriptor->id;
}

static bool return_target_is(const char *app_id)
{
    const char *target = app_shell_return_app_id();
    return target != NULL && app_id != NULL && strcmp(target, app_id) == 0;
}

static void mark_dirty(void)
{
    s_ui.dirty = true;
}

static void set_notice(shell_notice_t notice)
{
    s_ui.notice = notice;
    mark_dirty();
}

static void open_system_root(void)
{
    s_ui.notice = SHELL_NOTICE_NONE;
    s_ui.page = SHELL_PAGE_ROOT;
    esp_err_t error = app_shell_show_system_page();
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "open system page failed: %s", esp_err_to_name(error));
    }
    mark_dirty();
}

static void go_launcher(void)
{
    s_ui.notice = SHELL_NOTICE_NONE;
    (void)app_shell_show_launcher();
    mark_dirty();
}

static lv_obj_t *create_page_root(void)
{
    lv_obj_t *root = lv_obj_create(lv_screen_active());
    if (root == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(root);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_size(root, SHELL_SCREEN_W, SHELL_SCREEN_H);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_CLICKABLE);
    return root;
}

static void add_header(lv_obj_t *root, const char *title)
{
    lv_obj_t *label = nomi_label_create(root, title, CORE_UI_FONT_TITLE,
                                        CORE_UI_COLOR_TEXT);
    if (label != NULL) {
        lv_obj_set_width(label, LV_SIZE_CONTENT);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 80);
    }
}

static void add_notice(lv_obj_t *root)
{
    const char *text = notice_text(s_ui.notice);
    if (text == NULL) {
        return;
    }
    lv_obj_t *label = nomi_label_create(root, text, CORE_UI_FONT_BODY,
                                        CORE_UI_COLOR_DANGER);
    if (label != NULL) {
        lv_obj_set_width(label, LV_SIZE_CONTENT);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 114);
    }
}

static lv_obj_t *create_stack(lv_obj_t *root)
{
    lv_obj_t *stack = lv_obj_create(root);
    if (stack == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(stack);
    lv_obj_set_width(stack, 220);
    lv_obj_set_height(stack, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(stack, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(stack, 0, 0);
    lv_obj_set_style_pad_row(stack, 10, 0);
    lv_obj_set_flex_flow(stack, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(stack, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(stack, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(stack, LV_ALIGN_CENTER, 0, 31);
    return stack;
}

static lv_obj_t *create_row(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    if (row == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 212, 52);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    return row;
}

static lv_obj_t *add_button(lv_obj_t *parent, const char *text, int32_t width,
                            nomi_button_cb_t cb, void *ctx)
{
    lv_obj_t *button = nomi_button_create(parent, text, cb, ctx);
    if (button != NULL && width != 160) {
        lv_obj_set_width(button, width);
    }
    return button;
}

static lv_obj_t *add_compact_button(lv_obj_t *parent, const char *text,
                                    int32_t width, nomi_button_cb_t cb,
                                    void *ctx)
{
    lv_obj_t *button = add_button(parent, text, width, cb, ctx);
    if (button != NULL) {
        lv_obj_set_height(button, 42);
        lv_obj_set_style_pad_all(button, 6, 0);
    }
    return button;
}

static lv_obj_t *add_label(lv_obj_t *parent, const char *text,
                           core_ui_font_role_t font,
                           core_ui_color_role_t color)
{
    lv_obj_t *label = nomi_label_create(parent, text, font, color);
    if (label != NULL) {
        lv_obj_set_width(label, LV_SIZE_CONTENT);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    }
    return label;
}

static lv_obj_t *add_wrapped_label(lv_obj_t *parent, const char *text,
                                   int32_t width, core_ui_font_role_t font,
                                   core_ui_color_role_t color)
{
    lv_obj_t *label = nomi_label_create(parent, text, font, color);
    if (label != NULL) {
        lv_obj_set_width(label, width);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    }
    return label;
}

static void on_system_button(void *arg)
{
    (void)arg;
    open_system_root();
}

static void on_back(void *arg)
{
    (void)arg;
    if (s_ui.page == SHELL_PAGE_ROOT) {
        s_ui.notice = SHELL_NOTICE_NONE;
        esp_err_t error = app_shell_system_back();
        if (error != ESP_OK) {
            s_ui.notice = SHELL_NOTICE_OPEN_FAILED;
        }
        s_ui.page = SHELL_PAGE_ROOT;
        mark_dirty();
        return;
    }
    s_ui.notice = SHELL_NOTICE_NONE;
    s_ui.page = shell_page_back(s_ui.page);
    mark_dirty();
}

static void on_open_page(shell_system_page_t page)
{
    s_ui.notice = SHELL_NOTICE_NONE;
    s_ui.page = page;
    mark_dirty();
}

static void on_open_control(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_CONTROL);
}

static void on_open_settings(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_SETTINGS);
}

static void on_open_language(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_LANGUAGE);
}

static void on_open_screen_off(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_SCREEN_OFF);
}

static void on_open_apps(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_APPS);
}

static void on_open_power(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_POWER);
}

static void on_confirm_restart_page(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_CONFIRM_RESTART);
}

static void on_confirm_shutdown_page(void *arg)
{
    (void)arg;
    on_open_page(SHELL_PAGE_CONFIRM_SHUTDOWN);
}

static void on_app_card_event(lv_event_t *event)
{
    const char *app_id = lv_event_get_user_data(event);
    if (app_id == NULL) {
        return;
    }
    s_ui.notice = SHELL_NOTICE_NONE;
    esp_err_t error = app_shell_activate(app_id);
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_OPEN_FAILED;
    }
    mark_dirty();
}

static void on_app_toggle(void *arg)
{
    const char *app_id = arg;
    if (app_id == NULL) {
        return;
    }
    s_ui.notice = SHELL_NOTICE_NONE;
    bool enabled = app_shell_is_enabled(app_id);
    esp_err_t error = app_shell_set_enabled(app_id, !enabled);
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_SAVE_FAILED;
    }
    mark_dirty();
}

static void move_app(const char *app_id, int delta)
{
    if (app_id == NULL) {
        return;
    }
    size_t count = app_shell_visible_count();
    if (count < 2) {
        return;
    }
    const char **ids = calloc(count, sizeof *ids);
    if (ids == NULL) {
        set_notice(SHELL_NOTICE_SAVE_FAILED);
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        const app_descriptor_t *descriptor = app_shell_visible_get(i);
        ids[i] = descriptor != NULL ? descriptor->id : NULL;
    }
    size_t index = count;
    for (size_t i = 0; i < count; ++i) {
        if (ids[i] != NULL && strcmp(ids[i], app_id) == 0) {
            index = i;
            break;
        }
    }
    int target = (int)index + delta;
    if (index >= count || target < 0 || target >= (int)count) {
        free(ids);
        return;
    }
    const char *tmp = ids[index];
    ids[index] = ids[target];
    ids[target] = tmp;
    s_ui.notice = SHELL_NOTICE_NONE;
    esp_err_t error = app_shell_set_order(ids, count);
    free(ids);
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_SAVE_FAILED;
    }
    mark_dirty();
}

static void on_app_up(void *arg)
{
    move_app(arg, -1);
}

static void on_app_down(void *arg)
{
    move_app(arg, 1);
}

static void on_brightness_adjust(int delta)
{
    shell_brightness_t next = shell_brightness_adjust(s_ui.brightness, delta);
    if (next == s_ui.brightness) {
        return;
    }
    s_ui.notice = SHELL_NOTICE_NONE;
    shell_brightness_t applied = s_ui.brightness;
    esp_err_t error = shell_control_set_brightness(&s_ui.display_port, next,
                                                   &applied);
    s_ui.brightness = applied;
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_BRIGHTNESS_FAILED;
    }
    mark_dirty();
}

static void on_brightness_down(void *arg)
{
    (void)arg;
    on_brightness_adjust(-1);
}

static void on_brightness_up(void *arg)
{
    (void)arg;
    on_brightness_adjust(1);
}

static void on_timeout_adjust(int delta)
{
    shell_screen_off_t next = shell_screen_off_adjust(s_ui.screen_off, delta);
    if (next == s_ui.screen_off) {
        return;
    }
    s_ui.notice = SHELL_NOTICE_NONE;
    shell_screen_off_t applied = s_ui.screen_off;
    esp_err_t error = shell_control_set_screen_off(next, &applied);
    s_ui.screen_off = applied;
    s_ui.screen_off_seconds = shell_screen_off_seconds(applied);
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_SAVE_FAILED;
    }
    mark_dirty();
}

static void on_timeout_down(void *arg)
{
    (void)arg;
    on_timeout_adjust(-1);
}

static void on_timeout_up(void *arg)
{
    (void)arg;
    on_timeout_adjust(1);
}

static void on_language_toggle(void *arg)
{
    (void)arg;
    shell_language_t next = shell_language_toggle(s_ui.language);
    shell_language_t applied = s_ui.language;
    s_ui.notice = SHELL_NOTICE_NONE;
    esp_err_t error = shell_control_set_language(next, &applied);
    s_ui.language = applied;
    if (error != ESP_OK) {
        s_ui.notice = SHELL_NOTICE_SAVE_FAILED;
    }
    mark_dirty();
}

static void on_screen_off_now(void *arg)
{
    (void)arg;
    s_ui.notice = SHELL_NOTICE_NONE;
    s_ui.pending_sleep = true;
}

static void on_confirm_restart(void *arg)
{
    (void)arg;
    s_ui.notice = SHELL_NOTICE_NONE;
    esp_err_t error = core_power_restart();
    if (error != ESP_OK) {
        s_ui.page = SHELL_PAGE_POWER;
        s_ui.notice = SHELL_NOTICE_RESTART_FAILED;
        mark_dirty();
    }
}

static void on_confirm_shutdown(void *arg)
{
    (void)arg;
    s_ui.notice = SHELL_NOTICE_NONE;
    esp_err_t error = core_power_shutdown();
    if (error != ESP_OK) {
        s_ui.page = SHELL_PAGE_POWER;
        s_ui.notice = SHELL_NOTICE_POWER_OFF_FAILED;
        mark_dirty();
    }
}

static void on_cancel_confirm(void *arg)
{
    (void)arg;
    s_ui.notice = SHELL_NOTICE_NONE;
    s_ui.page = SHELL_PAGE_POWER;
    mark_dirty();
}

static void gesture_strip_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t *indev = lv_event_get_indev(event);
        if (indev == NULL) {
            indev = lv_indev_active();
        }
        if (indev == NULL) {
            return;
        }
        lv_point_t point;
        lv_indev_get_point(indev, &point);
        s_ui.gesture_side = (int)(intptr_t)lv_event_get_user_data(event);
        s_ui.gesture_start_x = point.x;
        s_ui.gesture_start_y = point.y;
        return;
    }
    if (code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
        return;
    }
    if (s_ui.gesture_side < 0) {
        return;
    }
    int side = s_ui.gesture_side;
    s_ui.gesture_side = -1;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (indev == NULL) {
        indev = lv_indev_active();
    }
    if (indev == NULL) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    int dx = (int)point.x - (int)s_ui.gesture_start_x;
    int dy = (int)point.y - (int)s_ui.gesture_start_y;
    if (abs(dx) < SHELL_GESTURE_MIN_DX || abs(dx) < 2 * abs(dy)) {
        return;
    }
    if (side == 0 && dx > 0) {
        go_launcher();
    } else if (side == 1 && dx < 0) {
        app_shell_foreground_kind_t foreground = app_shell_foreground();
        if (foreground == APP_SHELL_FOREGROUND_LAUNCHER
            || foreground == APP_SHELL_FOREGROUND_APP) {
            open_system_root();
        }
    }
}

static void wake_overlay_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        s_ui.wake_pending = true;
        s_ui.wake_release = false;
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_ui.wake_release = true;
    }
}

static lv_obj_t *make_launcher_card(lv_obj_t *parent, int32_t height,
                                    const app_descriptor_t *descriptor)
{
    lv_obj_t *card = nomi_card_create(parent);
    if (card == NULL) {
        return NULL;
    }
    lv_obj_set_size(card, 300, height);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);
    lv_obj_add_event_cb(card, on_app_card_event, LV_EVENT_CLICKED,
                        (void *)descriptor->id);
    lv_obj_t *name = nomi_label_create(card, app_name(descriptor),
                                       CORE_UI_FONT_LABEL_BOLD,
                                       CORE_UI_COLOR_TEXT);
    if (name != NULL) {
        lv_obj_set_width(name, LV_SIZE_CONTENT);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (return_target_is(descriptor->id)) {
        lv_obj_t *more = nomi_label_create(card, tr("继续", "Continue"),
                                           CORE_UI_FONT_CAPTION,
                                           CORE_UI_COLOR_TEXT_SECONDARY);
        if (more != NULL) {
            lv_obj_set_width(more, LV_SIZE_CONTENT);
            lv_obj_set_style_text_align(more, LV_TEXT_ALIGN_CENTER, 0);
        }
    }
    return card;
}

static void build_launcher(void)
{
    lv_obj_t *root = create_page_root();
    if (root == NULL) {
        ESP_LOGW(TAG, "launcher root allocation failed");
        return;
    }
    s_ui.page_root = root;
    add_header(root, tr("应用", "Apps"));
    add_notice(root);
    size_t count = app_shell_visible_count();
    if (count == 0) {
        lv_obj_t *empty =
            add_wrapped_label(root,
                              tr("没有已启用的应用\n请在系统设置中启用应用",
                                 "No apps enabled\nEnable apps in Settings"),
                              260, CORE_UI_FONT_BODY, CORE_UI_COLOR_TEXT_MUTED);
        if (empty != NULL) {
            lv_obj_align(empty, LV_ALIGN_CENTER, 0, 10);
        }
    } else if (count == 1) {
        const app_descriptor_t *descriptor = app_shell_visible_get(0);
        if (descriptor != NULL) {
            lv_obj_t *card = make_launcher_card(root, 88, descriptor);
            if (card != NULL) {
                lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
            }
        }
    } else {
        lv_obj_t *list = nomi_list_create(root);
        if (list != NULL) {
            lv_obj_set_size(list, 300, 182);
            lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 136);
            for (size_t i = 0; i < count; ++i) {
                const app_descriptor_t *descriptor = app_shell_visible_get(i);
                if (descriptor != NULL) {
                    (void)make_launcher_card(list, 84, descriptor);
                }
            }
        }
    }
    lv_obj_t *system = add_button(root, tr("系统", "System"), 160,
                                  on_system_button, NULL);
    if (system != NULL) {
        lv_obj_align(system, LV_ALIGN_BOTTOM_MID, 0, -80);
    }
}

static void make_app_row(lv_obj_t *list, const app_descriptor_t *descriptor,
                         shell_language_t language)
{
    (void)language;
    bool enabled = app_shell_is_enabled(descriptor->id);
    lv_obj_t *card = nomi_card_create(list);
    if (card == NULL) {
        return;
    }
    lv_obj_set_size(card, 300, 92);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 4, 0);
    char text[96];
    snprintf(text, sizeof text, "%s · %s", app_name(descriptor),
             enabled ? tr("已启用", "Enabled") : tr("已停用", "Disabled"));
    lv_obj_t *name = nomi_label_create(card, text, CORE_UI_FONT_BODY,
                                       enabled ? CORE_UI_COLOR_TEXT
                                               : CORE_UI_COLOR_TEXT_MUTED);
    if (name != NULL) {
        lv_obj_set_width(name, 280);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    }
    lv_obj_t *row = lv_obj_create(card);
    if (row == NULL) {
        return;
    }
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 280, 42);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    size_t visible = app_shell_visible_count();
    if (enabled && visible > 1) {
        add_compact_button(row, tr("上移", "Up"), 68, on_app_up,
                           (void *)descriptor->id);
        add_compact_button(row, tr("下移", "Down"), 68, on_app_down,
                           (void *)descriptor->id);
    }
    add_compact_button(row, enabled ? tr("停用", "Disable") : tr("启用", "Enable"),
                       104, on_app_toggle, (void *)descriptor->id);
}

static void build_system_page(void)
{
    lv_obj_t *root = create_page_root();
    if (root == NULL) {
        ESP_LOGW(TAG, "system page root allocation failed");
        return;
    }
    s_ui.page_root = root;
    add_header(root, page_title(s_ui.page));
    add_notice(root);
    if (s_ui.page == SHELL_PAGE_APPS) {
        lv_obj_t *list = nomi_list_create(root);
        if (list != NULL) {
            lv_obj_set_size(list, 300, 186);
            lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 136);
            size_t count = app_registry_count();
            for (size_t i = 0; i < count; ++i) {
                const app_descriptor_t *descriptor = app_registry_get(i);
                if (descriptor != NULL) {
                    make_app_row(list, descriptor, s_ui.language);
                }
            }
            if (count == 0) {
                lv_obj_t *empty =
                    add_wrapped_label(list, tr("没有应用", "No apps"), 260,
                                      CORE_UI_FONT_BODY,
                                      CORE_UI_COLOR_TEXT_MUTED);
                if (empty != NULL) {
                    lv_obj_align(empty, LV_ALIGN_CENTER, 0, 0);
                }
            }
        }
        lv_obj_t *back = add_button(root, tr("返回", "Back"), 160, on_back,
                                    NULL);
        if (back != NULL) {
            lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -80);
        }
        return;
    }
    lv_obj_t *stack = create_stack(root);
    if (stack == NULL) {
        ESP_LOGW(TAG, "system stack allocation failed");
        return;
    }
    switch (s_ui.page) {
    case SHELL_PAGE_ROOT:
        add_button(stack, tr("控制中心", "Control Center"), 160,
                   on_open_control, NULL);
        add_button(stack, tr("设置", "Settings"), 160, on_open_settings, NULL);
        add_button(stack, tr("电源", "Power"), 160, on_open_power, NULL);
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    case SHELL_PAGE_CONTROL: {
        char text[64];
        snprintf(text, sizeof text, "%s %u%%", tr("亮度", "Brightness"),
                 shell_brightness_percent(s_ui.brightness));
        add_label(stack, text, CORE_UI_FONT_BODY, CORE_UI_COLOR_TEXT);
        lv_obj_t *row = create_row(stack);
        if (row != NULL) {
            add_button(row, "-", 100, on_brightness_down, NULL);
            add_button(row, "+", 100, on_brightness_up, NULL);
        }
        add_button(stack, tr("立即熄屏", "Screen Off"), 160,
                   on_screen_off_now, NULL);
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    }
    case SHELL_PAGE_SETTINGS:
        add_button(stack, tr("语言", "Language"), 160, on_open_language, NULL);
        add_button(stack, tr("自动熄屏", "Auto Screen Off"), 160,
                   on_open_screen_off, NULL);
        add_button(stack, tr("应用管理", "App Management"), 160,
                   on_open_apps, NULL);
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    case SHELL_PAGE_LANGUAGE:
        add_label(stack,
                  s_ui.language == SHELL_LANGUAGE_ZH_CN
                      ? "当前语言：简体中文"
                      : "Language: English",
                  CORE_UI_FONT_BODY, CORE_UI_COLOR_TEXT);
        add_button(stack,
                   s_ui.language == SHELL_LANGUAGE_ZH_CN
                       ? "切换到 English"
                       : "Switch to 简体中文",
                   220, on_language_toggle, NULL);
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    case SHELL_PAGE_SCREEN_OFF: {
        char text[96];
        snprintf(text, sizeof text, "%s%s",
                 tr("自动熄屏：", "Auto screen off: "),
                 timeout_value_label(s_ui.screen_off));
        add_label(stack, text, CORE_UI_FONT_BODY, CORE_UI_COLOR_TEXT);
        lv_obj_t *row = create_row(stack);
        if (row != NULL) {
            add_button(row, "-", 100, on_timeout_down, NULL);
            add_button(row, "+", 100, on_timeout_up, NULL);
        }
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    }
    case SHELL_PAGE_POWER:
        add_button(stack, tr("重启", "Restart"), 160,
                   on_confirm_restart_page, NULL);
        add_button(stack, tr("关机", "Power Off"), 160,
                   on_confirm_shutdown_page, NULL);
        add_button(stack, tr("返回", "Back"), 160, on_back, NULL);
        break;
    case SHELL_PAGE_CONFIRM_RESTART:
        add_wrapped_label(stack,
                          tr("设备将重新启动并恢复当前应用。",
                             "The device will restart and reopen the current app."),
                          220, CORE_UI_FONT_BODY,
                          CORE_UI_COLOR_TEXT_SECONDARY);
        add_button(stack, tr("取消", "Cancel"), 160, on_cancel_confirm, NULL);
        add_button(stack, tr("重启", "Restart"), 160, on_confirm_restart, NULL);
        break;
    case SHELL_PAGE_CONFIRM_SHUTDOWN:
        add_wrapped_label(stack, tr("按 PWR 键重新开机。",
                                    "Press PWR to power on again."),
                          220, CORE_UI_FONT_BODY,
                          CORE_UI_COLOR_TEXT_SECONDARY);
        add_button(stack, tr("取消", "Cancel"), 160, on_cancel_confirm, NULL);
        add_button(stack, tr("关机", "Power Off"), 160,
                   on_confirm_shutdown, NULL);
        break;
    default:
        break;
    }
}

static void destroy_page_root(void)
{
    if (s_ui.page_root != NULL) {
        lv_obj_delete(s_ui.page_root);
        s_ui.page_root = NULL;
    }
}

static void raise_gesture_layer(void)
{
    if (s_ui.gesture_layer != NULL) {
        lv_obj_move_foreground(s_ui.gesture_layer);
    }
}

static void sync_foreground(void)
{
    app_shell_foreground_kind_t foreground = app_shell_foreground();
    if (foreground == APP_SHELL_FOREGROUND_APP) {
        destroy_page_root();
        s_ui.built_foreground = foreground;
        s_ui.dirty = false;
        return;
    }
    if (foreground == APP_SHELL_FOREGROUND_LAUNCHER) {
        if (s_ui.built_foreground != foreground || s_ui.dirty) {
            destroy_page_root();
            s_ui.built_foreground = foreground;
            s_ui.built_page = SHELL_PAGE_ROOT;
            build_launcher();
            s_ui.dirty = false;
        }
        return;
    }
    if (foreground == APP_SHELL_FOREGROUND_SYSTEM) {
        if (s_ui.built_foreground != foreground
            || s_ui.built_page != s_ui.page || s_ui.dirty) {
            destroy_page_root();
            s_ui.built_foreground = foreground;
            s_ui.built_page = s_ui.page;
            build_system_page();
            s_ui.dirty = false;
        }
        return;
    }
    destroy_page_root();
    s_ui.built_foreground = foreground;
    s_ui.dirty = false;
}

static void create_gesture_layer(void)
{
    s_ui.gesture_layer = lv_obj_create(lv_screen_active());
    if (s_ui.gesture_layer == NULL) {
        ESP_LOGW(TAG, "gesture layer allocation failed");
        return;
    }
    lv_obj_remove_style_all(s_ui.gesture_layer);
    lv_obj_set_pos(s_ui.gesture_layer, 0, 0);
    lv_obj_set_size(s_ui.gesture_layer, SHELL_SCREEN_W, SHELL_SCREEN_H);
    lv_obj_set_style_bg_opa(s_ui.gesture_layer, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(s_ui.gesture_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_ui.gesture_layer, LV_OBJ_FLAG_CLICKABLE);
    for (int side = 0; side < 2; ++side) {
        lv_obj_t *strip = lv_obj_create(s_ui.gesture_layer);
        if (strip == NULL) {
            continue;
        }
        lv_obj_remove_style_all(strip);
        lv_obj_set_size(strip, SHELL_GESTURE_STRIP_W, SHELL_SCREEN_H);
        lv_obj_set_pos(strip, side == 0 ? 0 : SHELL_SCREEN_W - SHELL_GESTURE_STRIP_W,
                       0);
        lv_obj_set_style_bg_opa(strip, LV_OPA_TRANSP, 0);
        lv_obj_remove_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(strip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(strip, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(strip, gesture_strip_event, LV_EVENT_PRESSED,
                            (void *)(intptr_t)side);
        lv_obj_add_event_cb(strip, gesture_strip_event, LV_EVENT_RELEASED,
                            (void *)(intptr_t)side);
        lv_obj_add_event_cb(strip, gesture_strip_event, LV_EVENT_PRESS_LOST,
                            (void *)(intptr_t)side);
    }
    raise_gesture_layer();
}

static lv_obj_t *create_wake_overlay(void)
{
    lv_obj_t *overlay = lv_obj_create(lv_screen_active());
    if (overlay == NULL) {
        return NULL;
    }
    lv_obj_remove_style_all(overlay);
    lv_obj_set_pos(overlay, 0, 0);
    lv_obj_set_size(overlay, SHELL_SCREEN_W, SHELL_SCREEN_H);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(overlay, wake_overlay_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(overlay, wake_overlay_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(overlay, wake_overlay_event, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_move_foreground(overlay);
    return overlay;
}

static bool enter_sleep(uint32_t now)
{
    (void)now;
    if (!s_ui.screen_on) {
        return true;
    }
    if (s_ui.wake_overlay == NULL) {
        s_ui.wake_overlay = create_wake_overlay();
        if (s_ui.wake_overlay == NULL) {
            set_notice(SHELL_NOTICE_SLEEP_FAILED);
            return false;
        }
    }
    esp_err_t error = core_ui_display_set_powered(false);
    if (error != ESP_OK) {
        lv_obj_delete(s_ui.wake_overlay);
        s_ui.wake_overlay = NULL;
        set_notice(SHELL_NOTICE_SLEEP_FAILED);
        return false;
    }
    s_ui.screen_on = false;
    s_ui.pending_sleep = false;
    s_ui.wake_pending = false;
    s_ui.wake_release = false;
    s_ui.sleep_retry_at_ms = 0;
    lv_obj_move_foreground(s_ui.wake_overlay);
    ESP_LOGI(TAG, "screen off");
    return true;
}

static void process_wake(void)
{
    if (!s_ui.wake_pending) {
        return;
    }
    if (s_ui.screen_on || s_ui.wake_overlay == NULL) {
        s_ui.wake_pending = false;
        return;
    }
    if (core_ui_display_set_powered(true) != ESP_OK) {
        ESP_LOGW(TAG, "display wake failed");
        s_ui.wake_pending = false;
        s_ui.wake_release = false;
        return;
    }
    s_ui.screen_on = true;
    s_ui.wake_pending = false;
    s_ui.sleep_retry_at_ms = 0;
    lv_obj_set_style_bg_opa(s_ui.wake_overlay, LV_OPA_TRANSP, 0);
    ESP_LOGI(TAG, "screen on");
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static esp_err_t display_set_brightness(uint8_t percent, void *ctx)
{
    (void)ctx;
    return core_ui_display_set_brightness(percent);
}

void shell_ui_start(void)
{
    if (s_ui.started) {
        return;
    }
    memset(&s_ui, 0, sizeof s_ui);
    s_ui.started = true;
    s_ui.page = SHELL_PAGE_ROOT;
    s_ui.built_page = SHELL_PAGE_ROOT;
    s_ui.gesture_side = -1;
    s_ui.display_port.set_brightness = display_set_brightness;
    s_ui.display_port.ctx = NULL;
    s_ui.language = SHELL_LANGUAGE_ZH_CN;
    s_ui.brightness = SHELL_BRIGHTNESS_100;
    s_ui.screen_off = SHELL_SCREEN_OFF_NEVER;
    s_ui.screen_on = core_ui_display_is_powered();

    if (shell_control_read_language(&s_ui.language) != ESP_OK) {
        s_ui.language = SHELL_LANGUAGE_ZH_CN;
    }
    if (shell_control_read_screen_off(&s_ui.screen_off) == ESP_OK) {
        s_ui.screen_off_seconds = shell_screen_off_seconds(s_ui.screen_off);
    }
    if (shell_control_read_brightness(&s_ui.brightness) == ESP_OK) {
        if (s_ui.display_port.set_brightness(
                shell_brightness_percent(s_ui.brightness), NULL) != ESP_OK) {
            s_ui.brightness = SHELL_BRIGHTNESS_100;
            set_notice(SHELL_NOTICE_BRIGHTNESS_FAILED);
        }
    }
    create_gesture_layer();
    s_ui.built_foreground = APP_SHELL_FOREGROUND_NONE;
    sync_foreground();
    raise_gesture_layer();
    ESP_LOGI(TAG, "shell ui started");
}

void shell_ui_tick(void)
{
    if (!s_ui.started) {
        return;
    }
    uint32_t now = now_ms();
    process_wake();
    if (s_ui.screen_on && s_ui.wake_release && s_ui.wake_overlay != NULL) {
        lv_obj_delete(s_ui.wake_overlay);
        s_ui.wake_overlay = NULL;
        s_ui.wake_release = false;
    }
    if (s_ui.pending_sleep) {
        s_ui.pending_sleep = false;
        if (s_ui.screen_on) {
            (void)enter_sleep(now);
        }
    }
    if (s_ui.screen_on && (int32_t)(now - s_ui.sleep_retry_at_ms) >= 0
        && shell_control_should_sleep(
               now, core_ui_touch_last_activity_ms(), s_ui.screen_off_seconds,
               core_ui_touch_is_pressed(), s_ui.screen_on)) {
        if (!enter_sleep(now)) {
            s_ui.sleep_retry_at_ms = now + 5000u;
        }
    }
    sync_foreground();
    if (s_ui.wake_overlay != NULL) {
        lv_obj_move_foreground(s_ui.wake_overlay);
    } else {
        raise_gesture_layer();
    }
}
