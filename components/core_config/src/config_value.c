#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "nomi/config_internal.h"

static const core_config_setting_t *find_setting(
    const core_config_setting_t *settings,
    size_t count,
    const char *id)
{
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(settings[i].id, id) == 0) {
            return &settings[i];
        }
    }
    return NULL;
}

static bool enum_value_valid(const core_config_setting_t *setting,
                             const char *value)
{
    if (setting->options == NULL || value == NULL) {
        return false;
    }
    for (uint8_t i = 0; i < setting->option_count; ++i) {
        if (strcmp(setting->options[i].value, value) == 0) {
            return true;
        }
    }
    return false;
}

esp_err_t core_config_validate_value(const core_config_setting_t *settings,
                                     size_t count,
                                     const core_config_value_t *value)
{
    if (value == NULL || value->id == NULL || value->id[0] == '\0' ||
        count == 0 || settings == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    const core_config_setting_t *setting = find_setting(settings, count, value->id);
    if (setting == NULL || value->type != setting->type) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (value->reset_to_default) {
        return ESP_OK;
    }

    switch (value->type) {
    case CORE_CFG_TYPE_BOOL:
        return ESP_OK;
    case CORE_CFG_TYPE_INT:
        if (setting->min_int > setting->max_int ||
            value->i < setting->min_int ||
            value->i > setting->max_int) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_NUMBER:
        if (!isfinite(setting->min_number) ||
            !isfinite(setting->max_number) ||
            setting->min_number > setting->max_number ||
            !isfinite(value->n) ||
            value->n < setting->min_number ||
            value->n > setting->max_number) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_STRING:
        if (value->s == NULL || strlen(value->s) > setting->max_length) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_ENUM:
        return enum_value_valid(setting, value->s) ? ESP_OK
                                                   : ESP_ERR_NOMI_VALIDATION;
    }
    return ESP_ERR_NOMI_VALIDATION;
}
