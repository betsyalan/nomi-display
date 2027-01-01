#include <stddef.h>

#include "nomi/config_internal.h"

static const core_cfg_option_t language_options[] = {
    {.value = "zh-CN", .label_zh = "简体中文", .label_en = "Simplified Chinese"},
    {.value = "en-US", .label_zh = "English", .label_en = "English"},
};

static const core_cfg_option_t timezone_options[] = {
    {.value = "Asia/Shanghai", .label_zh = "上海", .label_en = "Shanghai"},
    {.value = "UTC", .label_zh = "UTC", .label_en = "UTC"},
};

static const core_cfg_option_t provider_options[] = {
    {.value = "auto", .label_zh = "自动", .label_en = "Auto"},
    {.value = "tencent", .label_zh = "腾讯天气", .label_en = "Tencent Weather"},
    {.value = "open_meteo", .label_zh = "Open-Meteo", .label_en = "Open-Meteo"},
};

static const core_cfg_option_t location_mode_options[] = {
    {.value = "auto_ip", .label_zh = "自动（公网 IP）", .label_en = "Auto (public IP)"},
    {.value = "manual", .label_zh = "手动", .label_en = "Manual"},
};

static const core_cfg_option_t units_options[] = {
    {.value = "metric", .label_zh = "公制", .label_en = "Metric"},
    {.value = "imperial", .label_zh = "英制", .label_en = "Imperial"},
};

static const core_cfg_option_t display_brightness_options[] = {
    {.value = "percent_20", .label_zh = "20%", .label_en = "20%"},
    {.value = "percent_40", .label_zh = "40%", .label_en = "40%"},
    {.value = "percent_60", .label_zh = "60%", .label_en = "60%"},
    {.value = "percent_80", .label_zh = "80%", .label_en = "80%"},
    {.value = "percent_100", .label_zh = "100%", .label_en = "100%"},
};

static const core_cfg_option_t screen_off_timeout_options[] = {
    {.value = "off", .label_zh = "关闭", .label_en = "Off"},
    {.value = "seconds_60", .label_zh = "1 分钟", .label_en = "1 minute"},
    {.value = "seconds_120", .label_zh = "2 分钟", .label_en = "2 minutes"},
    {.value = "seconds_300", .label_zh = "5 分钟", .label_en = "5 minutes"},
};

static const core_config_setting_t core_settings[] = {
    {
        .id = "language",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "zh-CN",
        .options = language_options,
        .option_count = 2,
        .label_zh = "语言",
        .label_en = "Language",
    },
    {
        .id = "timezone",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "Asia/Shanghai",
        .options = timezone_options,
        .option_count = 2,
        .label_zh = "时区",
        .label_en = "Time zone",
    },
    {
        .id = "weather_enabled",
        .type = CORE_CFG_TYPE_BOOL,
        .has_default = true,
        .default_bool = true,
        .label_zh = "启用天气",
        .label_en = "Enable weather",
    },
    {
        .id = "weather_provider",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "auto",
        .options = provider_options,
        .option_count = 3,
        .label_zh = "天气提供方",
        .label_en = "Weather provider",
    },
    {
        .id = "weather_latitude",
        .type = CORE_CFG_TYPE_NUMBER,
        .has_default = false,
        .min_number = -90.0,
        .max_number = 90.0,
        .label_zh = "纬度",
        .label_en = "Latitude",
    },
    {
        .id = "weather_longitude",
        .type = CORE_CFG_TYPE_NUMBER,
        .has_default = false,
        .min_number = -180.0,
        .max_number = 180.0,
        .label_zh = "经度",
        .label_en = "Longitude",
    },
    {
        .id = "weather_location_name",
        .type = CORE_CFG_TYPE_STRING,
        .has_default = false,
        .max_length = 64,
        .label_zh = "位置名称",
        .label_en = "Location name",
    },
    {
        .id = "weather_location_mode",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "auto_ip",
        .options = location_mode_options,
        .option_count = 2,
        .label_zh = "位置来源",
        .label_en = "Location source",
        .help_zh = "自动定位时手动经纬度优先；未设置时使用公网 IP。手动模式只使用手动坐标。",
        .help_en = "Manual coordinates override auto; otherwise locate by public IP. Manual mode uses manual coordinates only.",
    },
    {
        .id = "weather_units",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "metric",
        .options = units_options,
        .option_count = 2,
        .label_zh = "天气单位",
        .label_en = "Weather units",
    },
    {
        .id = "weather_refresh_minutes",
        .type = CORE_CFG_TYPE_INT,
        .has_default = true,
        .default_int = 30,
        .min_int = 10,
        .max_int = 180,
        .unit = "min",
        .label_zh = "刷新间隔",
        .label_en = "Refresh interval",
    },
    {
        .id = "display_brightness",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "percent_100",
        .options = display_brightness_options,
        .option_count = 5,
        .label_zh = "亮度",
        .label_en = "Brightness",
    },
    {
        .id = "screen_off_timeout",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "off",
        .options = screen_off_timeout_options,
        .option_count = 4,
        .label_zh = "自动熄屏",
        .label_en = "Auto screen off",
    },
};

const core_config_setting_t *core_config_core_schema(size_t *out_count)
{
    if (out_count != NULL) {
        *out_count = sizeof core_settings / sizeof core_settings[0];
    }
    return core_settings;
}
