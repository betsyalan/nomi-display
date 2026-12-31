#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "nomi/config_internal.h"

static bool is_lower(char c)
{
    return c >= 'a' && c <= 'z';
}

static bool is_upper(char c)
{
    return c >= 'A' && c <= 'Z';
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool valid_setting_id(const char *id)
{
    if (id == NULL || !is_lower(id[0])) {
        return false;
    }
    size_t length = 1;
    while (id[length] != '\0') {
        char c = id[length];
        if (!(is_lower(c) || is_digit(c) || c == '_')) {
            return false;
        }
        ++length;
        if (length > 32) {
            return false;
        }
    }
    return true;
}

static bool valid_option_value(const char *value)
{
    if (value == NULL || !(is_lower(value[0]) || is_upper(value[0]))) {
        return false;
    }
    size_t length = 1;
    while (value[length] != '\0') {
        char c = value[length];
        if (!(is_lower(c) || is_upper(c) || is_digit(c) || c == '.' ||
              c == '_' || c == '-' || c == '/')) {
            return false;
        }
        ++length;
        if (length > 32) {
            return false;
        }
    }
    return true;
}

static bool text_nonempty_limited(const char *text, size_t max_length)
{
    return text != NULL && text[0] != '\0' && strlen(text) <= max_length;
}

static bool text_nullable_limited(const char *text, size_t max_length)
{
    return text == NULL || strlen(text) <= max_length;
}

static bool valid_type(core_cfg_type_t type)
{
    int value = (int)type;
    return value >= (int)CORE_CFG_TYPE_BOOL && value <= (int)CORE_CFG_TYPE_ENUM;
}

static bool enum_has_default(const core_config_setting_t *setting)
{
    for (uint8_t i = 0; i < setting->option_count; ++i) {
        if (strcmp(setting->default_string, setting->options[i].value) == 0) {
            return true;
        }
    }
    return false;
}

static bool enum_schema_valid(const core_config_setting_t *setting)
{
    if (setting->options == NULL || setting->option_count == 0 ||
        setting->option_count > 8) {
        return false;
    }
    for (uint8_t i = 0; i < setting->option_count; ++i) {
        const core_cfg_option_t *option = &setting->options[i];
        if (!valid_option_value(option->value) ||
            !text_nonempty_limited(option->label_zh, 64) ||
            !text_nonempty_limited(option->label_en, 64)) {
            return false;
        }
        for (uint8_t j = 0; j < i; ++j) {
            if (strcmp(option->value, setting->options[j].value) == 0) {
                return false;
            }
        }
    }
    if (setting->has_default &&
        (setting->default_string == NULL || !enum_has_default(setting))) {
        return false;
    }
    return true;
}

static bool setting_valid(const core_config_setting_t *setting,
                          bool require_defaults)
{
    if (!valid_setting_id(setting->id) || !valid_type(setting->type)) {
        return false;
    }
    if (!text_nonempty_limited(setting->label_zh, 64) ||
        !text_nonempty_limited(setting->label_en, 64) ||
        !text_nullable_limited(setting->help_zh, 160) ||
        !text_nullable_limited(setting->help_en, 160) ||
        !text_nullable_limited(setting->unit, 16)) {
        return false;
    }
    if (require_defaults && !setting->has_default) {
        return false;
    }

    switch (setting->type) {
    case CORE_CFG_TYPE_BOOL:
        return true;
    case CORE_CFG_TYPE_INT:
        if (setting->min_int > setting->max_int) {
            return false;
        }
        return !setting->has_default ||
               (setting->default_int >= setting->min_int &&
                setting->default_int <= setting->max_int);
    case CORE_CFG_TYPE_NUMBER:
        if (!isfinite(setting->min_number) ||
            !isfinite(setting->max_number) ||
            setting->min_number > setting->max_number) {
            return false;
        }
        return !setting->has_default ||
               (isfinite(setting->default_number) &&
                setting->default_number >= setting->min_number &&
                setting->default_number <= setting->max_number);
    case CORE_CFG_TYPE_STRING:
        if (setting->max_length < 1 || setting->max_length > 1024) {
            return false;
        }
        return !setting->has_default ||
               (setting->default_string != NULL &&
                strlen(setting->default_string) <= setting->max_length);
    case CORE_CFG_TYPE_ENUM:
        return enum_schema_valid(setting);
    }
    return false;
}

esp_err_t core_config_validate_settings(const core_config_setting_t *settings,
                                        size_t count,
                                        size_t max_count,
                                        bool require_defaults)
{
    if (count > max_count || (count > 0 && settings == NULL)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!setting_valid(&settings[i], require_defaults)) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(settings[i].id, settings[j].id) == 0) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    return ESP_OK;
}
