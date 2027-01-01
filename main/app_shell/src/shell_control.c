#include "nomi/shell_control.h"

#include <stddef.h>
#include <string.h>

#include "nomi/config_internal.h"

static const char *const s_brightness_values[] = {
    "percent_20", "percent_40", "percent_60", "percent_80", "percent_100"};
static const uint8_t s_brightness_percents[] = {20, 40, 60, 80, 100};

static const char *const s_screen_off_values[] = {
    "off", "seconds_60", "seconds_120", "seconds_300"};
static const uint32_t s_screen_off_seconds[] = {0, 60, 120, 300};

static bool brightness_valid(shell_brightness_t level)
{
    return (int)level >= (int)SHELL_BRIGHTNESS_20
           && (int)level <= (int)SHELL_BRIGHTNESS_100;
}

static bool screen_off_valid(shell_screen_off_t level)
{
    return (int)level >= (int)SHELL_SCREEN_OFF_NEVER
           && (int)level <= (int)SHELL_SCREEN_OFF_300;
}

static bool language_valid(shell_language_t language)
{
    return language == SHELL_LANGUAGE_ZH_CN || language == SHELL_LANGUAGE_EN_US;
}

shell_brightness_t shell_brightness_from_config(const char *value)
{
    if (value != NULL) {
        for (size_t i = 0; i < 5; ++i) {
            if (strcmp(value, s_brightness_values[i]) == 0) {
                return (shell_brightness_t)i;
            }
        }
    }
    return SHELL_BRIGHTNESS_100;
}

const char *shell_brightness_config_value(shell_brightness_t level)
{
    if (!brightness_valid(level)) {
        return s_brightness_values[4];
    }
    return s_brightness_values[(size_t)level];
}

uint8_t shell_brightness_percent(shell_brightness_t level)
{
    if (!brightness_valid(level)) {
        return s_brightness_percents[4];
    }
    return s_brightness_percents[(size_t)level];
}

shell_brightness_t shell_brightness_adjust(shell_brightness_t level, int delta)
{
    int index = brightness_valid(level) ? (int)level : (int)SHELL_BRIGHTNESS_100;
    index += delta;
    if (index < (int)SHELL_BRIGHTNESS_20) {
        index = (int)SHELL_BRIGHTNESS_20;
    } else if (index > (int)SHELL_BRIGHTNESS_100) {
        index = (int)SHELL_BRIGHTNESS_100;
    }
    return (shell_brightness_t)index;
}

shell_screen_off_t shell_screen_off_from_config(const char *value)
{
    if (value != NULL) {
        for (size_t i = 0; i < 4; ++i) {
            if (strcmp(value, s_screen_off_values[i]) == 0) {
                return (shell_screen_off_t)i;
            }
        }
    }
    return SHELL_SCREEN_OFF_NEVER;
}

const char *shell_screen_off_config_value(shell_screen_off_t level)
{
    if (!screen_off_valid(level)) {
        return s_screen_off_values[0];
    }
    return s_screen_off_values[(size_t)level];
}

uint32_t shell_screen_off_seconds(shell_screen_off_t level)
{
    if (!screen_off_valid(level)) {
        return s_screen_off_seconds[0];
    }
    return s_screen_off_seconds[(size_t)level];
}

shell_screen_off_t shell_screen_off_adjust(shell_screen_off_t level, int delta)
{
    int index = screen_off_valid(level) ? (int)level : 0;
    index = (index + delta) % 4;
    if (index < 0) {
        index += 4;
    }
    return (shell_screen_off_t)index;
}

shell_language_t shell_language_from_config(const char *value)
{
    if (value != NULL && strcmp(value, "en-US") == 0) {
        return SHELL_LANGUAGE_EN_US;
    }
    return SHELL_LANGUAGE_ZH_CN;
}

const char *shell_language_config_value(shell_language_t language)
{
    return language == SHELL_LANGUAGE_EN_US ? "en-US" : "zh-CN";
}

shell_language_t shell_language_toggle(shell_language_t language)
{
    return language == SHELL_LANGUAGE_EN_US ? SHELL_LANGUAGE_ZH_CN
                                             : SHELL_LANGUAGE_EN_US;
}

shell_system_page_t shell_page_back(shell_system_page_t page)
{
    switch (page) {
    case SHELL_PAGE_CONTROL:
    case SHELL_PAGE_SETTINGS:
    case SHELL_PAGE_POWER:
        return SHELL_PAGE_ROOT;
    case SHELL_PAGE_LANGUAGE:
    case SHELL_PAGE_SCREEN_OFF:
    case SHELL_PAGE_APPS:
        return SHELL_PAGE_SETTINGS;
    case SHELL_PAGE_CONFIRM_RESTART:
    case SHELL_PAGE_CONFIRM_SHUTDOWN:
        return SHELL_PAGE_POWER;
    case SHELL_PAGE_ROOT:
    default:
        return SHELL_PAGE_ROOT;
    }
}

static esp_err_t read_config_enum(const char *id, char *out, size_t out_size)
{
    size_t len = out_size;
    return core_config_get_core_enum(id, out, &len);
}

esp_err_t shell_control_read_brightness(shell_brightness_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char value[24];
    esp_err_t error = read_config_enum("display_brightness", value, sizeof value);
    if (error != ESP_OK) {
        return error;
    }
    *out = shell_brightness_from_config(value);
    return ESP_OK;
}

esp_err_t shell_control_read_screen_off(shell_screen_off_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char value[24];
    esp_err_t error = read_config_enum("screen_off_timeout", value, sizeof value);
    if (error != ESP_OK) {
        return error;
    }
    *out = shell_screen_off_from_config(value);
    return ESP_OK;
}

esp_err_t shell_control_read_language(shell_language_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char value[24];
    esp_err_t error = read_config_enum("language", value, sizeof value);
    if (error != ESP_OK) {
        return error;
    }
    *out = shell_language_from_config(value);
    return ESP_OK;
}

esp_err_t shell_control_set_brightness(const shell_display_port_t *port,
                                       shell_brightness_t next,
                                       shell_brightness_t *out_applied)
{
    if (port == NULL || port->set_brightness == NULL || out_applied == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    shell_brightness_t current = SHELL_BRIGHTNESS_100;
    esp_err_t error = shell_control_read_brightness(&current);
    if (error != ESP_OK) {
        *out_applied = SHELL_BRIGHTNESS_100;
        return error;
    }
    if (!brightness_valid(next)) {
        *out_applied = current;
        return ESP_ERR_NOMI_VALIDATION;
    }
    error = port->set_brightness(shell_brightness_percent(next), port->ctx);
    if (error != ESP_OK) {
        *out_applied = current;
        return error;
    }
    core_config_value_t value = {
        .id = "display_brightness",
        .type = CORE_CFG_TYPE_ENUM,
        .s = shell_brightness_config_value(next),
    };
    core_config_patch_result_t result = {0};
    error = core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                   &value, 1, &result);
    if (error != ESP_OK) {
        (void)port->set_brightness(shell_brightness_percent(current), port->ctx);
        *out_applied = current;
        return error;
    }
    *out_applied = next;
    return ESP_OK;
}

esp_err_t shell_control_set_screen_off(shell_screen_off_t next,
                                       shell_screen_off_t *out_applied)
{
    if (out_applied == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    shell_screen_off_t current = SHELL_SCREEN_OFF_NEVER;
    esp_err_t error = shell_control_read_screen_off(&current);
    if (error != ESP_OK) {
        *out_applied = SHELL_SCREEN_OFF_NEVER;
        return error;
    }
    if (!screen_off_valid(next)) {
        *out_applied = current;
        return ESP_ERR_NOMI_VALIDATION;
    }
    core_config_value_t value = {
        .id = "screen_off_timeout",
        .type = CORE_CFG_TYPE_ENUM,
        .s = shell_screen_off_config_value(next),
    };
    core_config_patch_result_t result = {0};
    error = core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                   &value, 1, &result);
    *out_applied = error == ESP_OK ? next : current;
    return error;
}

esp_err_t shell_control_set_language(shell_language_t next,
                                     shell_language_t *out_applied)
{
    if (out_applied == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    shell_language_t current = SHELL_LANGUAGE_ZH_CN;
    esp_err_t error = shell_control_read_language(&current);
    if (error != ESP_OK) {
        *out_applied = SHELL_LANGUAGE_ZH_CN;
        return error;
    }
    if (!language_valid(next)) {
        *out_applied = current;
        return ESP_ERR_NOMI_VALIDATION;
    }
    core_config_value_t value = {
        .id = "language",
        .type = CORE_CFG_TYPE_ENUM,
        .s = shell_language_config_value(next),
    };
    core_config_patch_result_t result = {0};
    error = core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0,
                                   &value, 1, &result);
    *out_applied = error == ESP_OK ? next : current;
    return error;
}

bool shell_control_should_sleep(uint32_t now_ms, uint32_t last_activity_ms,
                                uint32_t timeout_seconds, bool touch_pressed,
                                bool display_on)
{
    if (!display_on || touch_pressed || timeout_seconds == 0) {
        return false;
    }
    uint32_t elapsed = (uint32_t)(now_ms - last_activity_ms);
    uint32_t threshold = timeout_seconds * 1000u;
    return elapsed >= threshold;
}
