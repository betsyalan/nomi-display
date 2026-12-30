#ifndef NOMI_HOST_CONFIG_FIXTURES_H
#define NOMI_HOST_CONFIG_FIXTURES_H

#include "nomi/config.h"

static const core_cfg_option_t fixture_language_options[] = {
    {.value = "zh-CN", .label_zh = "中文", .label_en = "Chinese"},
    {.value = "en-US", .label_zh = "English", .label_en = "English"},
};

static inline core_config_setting_t fixture_bool_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_enabled";
    setting.type = CORE_CFG_TYPE_BOOL;
    setting.has_default = true;
    setting.default_bool = true;
    setting.label_zh = "启用天气";
    setting.label_en = "Enable weather";
    return setting;
}

static inline core_config_setting_t fixture_int_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_refresh_minutes";
    setting.type = CORE_CFG_TYPE_INT;
    setting.has_default = true;
    setting.default_int = 30;
    setting.min_int = 10;
    setting.max_int = 180;
    setting.label_zh = "刷新间隔";
    setting.label_en = "Refresh interval";
    return setting;
}

static inline core_config_setting_t fixture_number_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_latitude";
    setting.type = CORE_CFG_TYPE_NUMBER;
    setting.has_default = true;
    setting.default_number = 22.5;
    setting.min_number = -90.0;
    setting.max_number = 90.0;
    setting.label_zh = "纬度";
    setting.label_en = "Latitude";
    return setting;
}

static inline core_config_setting_t fixture_string_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_location_name";
    setting.type = CORE_CFG_TYPE_STRING;
    setting.has_default = true;
    setting.default_string = "上海";
    setting.max_length = 64;
    setting.label_zh = "位置";
    setting.label_en = "Location";
    return setting;
}

static inline core_config_setting_t fixture_enum_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "language";
    setting.type = CORE_CFG_TYPE_ENUM;
    setting.has_default = true;
    setting.default_string = "zh-CN";
    setting.options = fixture_language_options;
    setting.option_count = 2;
    setting.label_zh = "语言";
    setting.label_en = "Language";
    return setting;
}

#endif
