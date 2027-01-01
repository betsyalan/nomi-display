#ifndef NOMI_SHELL_CONTROL_H
#define NOMI_SHELL_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef enum {
    SHELL_BRIGHTNESS_20 = 0,
    SHELL_BRIGHTNESS_40,
    SHELL_BRIGHTNESS_60,
    SHELL_BRIGHTNESS_80,
    SHELL_BRIGHTNESS_100,
} shell_brightness_t;

typedef enum {
    SHELL_SCREEN_OFF_NEVER = 0,
    SHELL_SCREEN_OFF_60,
    SHELL_SCREEN_OFF_120,
    SHELL_SCREEN_OFF_300,
} shell_screen_off_t;

typedef enum {
    SHELL_LANGUAGE_ZH_CN = 0,
    SHELL_LANGUAGE_EN_US,
} shell_language_t;

typedef enum {
    SHELL_PAGE_ROOT = 0,
    SHELL_PAGE_CONTROL,
    SHELL_PAGE_SETTINGS,
    SHELL_PAGE_LANGUAGE,
    SHELL_PAGE_SCREEN_OFF,
    SHELL_PAGE_APPS,
    SHELL_PAGE_POWER,
    SHELL_PAGE_CONFIRM_RESTART,
    SHELL_PAGE_CONFIRM_SHUTDOWN,
} shell_system_page_t;

typedef struct {
    esp_err_t (*set_brightness)(uint8_t percent, void *ctx);
    void *ctx;
} shell_display_port_t;

shell_brightness_t shell_brightness_from_config(const char *value);
const char *shell_brightness_config_value(shell_brightness_t level);
uint8_t shell_brightness_percent(shell_brightness_t level);
shell_brightness_t shell_brightness_adjust(shell_brightness_t level, int delta);

shell_screen_off_t shell_screen_off_from_config(const char *value);
const char *shell_screen_off_config_value(shell_screen_off_t level);
uint32_t shell_screen_off_seconds(shell_screen_off_t level);
shell_screen_off_t shell_screen_off_adjust(shell_screen_off_t level, int delta);

shell_language_t shell_language_from_config(const char *value);
const char *shell_language_config_value(shell_language_t language);
shell_language_t shell_language_toggle(shell_language_t language);

shell_system_page_t shell_page_back(shell_system_page_t page);

esp_err_t shell_control_read_brightness(shell_brightness_t *out);
esp_err_t shell_control_read_screen_off(shell_screen_off_t *out);
esp_err_t shell_control_read_language(shell_language_t *out);

esp_err_t shell_control_set_brightness(const shell_display_port_t *port,
                                       shell_brightness_t next,
                                       shell_brightness_t *out_applied);
esp_err_t shell_control_set_screen_off(shell_screen_off_t next,
                                       shell_screen_off_t *out_applied);
esp_err_t shell_control_set_language(shell_language_t next,
                                     shell_language_t *out_applied);

bool shell_control_should_sleep(uint32_t now_ms, uint32_t last_activity_ms,
                                uint32_t timeout_seconds, bool touch_pressed,
                                bool display_on);

#endif
