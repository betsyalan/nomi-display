#include "nomi/ui_theme_table.h"

uint32_t core_ui_theme_rgb(core_ui_color_role_t role)
{
    switch (role) {
    case CORE_UI_COLOR_BG:
        return 0x000000u;
    case CORE_UI_COLOR_TEXT:
        return 0xF2F7FAu;
    case CORE_UI_COLOR_TEXT_MUTED:
        return 0x97A9B8u;
    case CORE_UI_COLOR_ACCENT:
        return 0x5DA9FFu;
    case CORE_UI_COLOR_SURFACE:
        return 0x0E2233u;
    case CORE_UI_COLOR_DANGER:
        return 0xFF6B6Bu;
    case CORE_UI_COLOR_SUCCESS:
        return 0x7EE787u;
    case CORE_UI_COLOR_WARNING:
        return 0xFFB86Bu;
    default:
        return 0u;
    }
}

uint16_t core_ui_theme_font_size(core_ui_font_role_t role)
{
    switch (role) {
    case CORE_UI_FONT_BODY:
        return 16u;
    case CORE_UI_FONT_TITLE:
        return 20u;
    case CORE_UI_FONT_H1:
        return 32u;
    case CORE_UI_FONT_CAPTION:
        return 14u;
    case CORE_UI_FONT_LABEL_BOLD:
        return 16u;
    default:
        return 0u;
    }
}
