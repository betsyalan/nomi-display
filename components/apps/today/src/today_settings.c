#include "today_settings.h"

static const core_cfg_option_t s_clock_style_options[] = {
    {.value = "classic", .label_zh = "经典", .label_en = "Classic"},
    {.value = "minimal", .label_zh = "极简", .label_en = "Minimal"},
    {.value = "sunset", .label_zh = "日落", .label_en = "Sunset"},
    {.value = "mint", .label_zh = "薄荷", .label_en = "Mint"},
};

const core_config_setting_t today_settings_items[] = {
    {
        .id = "clock_style",
        .type = CORE_CFG_TYPE_ENUM,
        .has_default = true,
        .default_string = "classic",
        .options = s_clock_style_options,
        .option_count = sizeof s_clock_style_options
                        / sizeof s_clock_style_options[0],
        .label_zh = "时钟样式",
        .label_en = "Clock style",
        .help_zh = "Today 的配色与外圈进度环/刻度样式",
        .help_en = "Color style, progress ring and dial ticks for Today",
    },
    {
        .id = "show_seconds",
        .type = CORE_CFG_TYPE_BOOL,
        .has_default = true,
        .default_bool = true,
        .label_zh = "显示秒",
        .label_en = "Show seconds",
        .help_zh = "在主时钟旁显示秒",
        .help_en = "Show seconds beside the clock",
    },
    {
        .id = "show_lunar",
        .type = CORE_CFG_TYPE_BOOL,
        .has_default = true,
        .default_bool = true,
        .label_zh = "显示农历与干支",
        .label_en = "Show lunar date & Ganzhi",
        .help_zh = "显示本地农历日期与干支",
        .help_en = "Show locally calculated lunar date and Ganzhi",
    },
};

_Static_assert(sizeof today_settings_items
                       / sizeof today_settings_items[0]
                   == TODAY_SETTINGS_COUNT,
               "Today settings count must match the descriptor");

const core_config_setting_t *today_settings_schema(size_t *count)
{
    if (count != NULL) {
        *count = sizeof today_settings_items / sizeof today_settings_items[0];
    }
    return today_settings_items;
}
