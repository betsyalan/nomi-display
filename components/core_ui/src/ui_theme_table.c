#include "nomi/ui_theme_table.h"

uint32_t core_ui_theme_rgb(core_ui_color_role_t role)
{
    switch (role) {
    case CORE_UI_COLOR_BG:
        return 0x000000u;
    case CORE_UI_COLOR_TEXT:
        return 0xF2F6FAu;
    case CORE_UI_COLOR_TEXT_MUTED:
        return 0x7F8C9Au;
    case CORE_UI_COLOR_ACCENT:
        return 0x8FC7F5u;
    case CORE_UI_COLOR_SURFACE:
        return 0x0A1016u;
    case CORE_UI_COLOR_DANGER:
        return 0xE88A8Au;
    case CORE_UI_COLOR_SUCCESS:
        return 0x86CFA8u;
    case CORE_UI_COLOR_WARNING:
        return 0xE8BE82u;
    case CORE_UI_COLOR_SURFACE_RAISED:
        return 0x111A23u;
    case CORE_UI_COLOR_BORDER:
        return 0x1D2A36u;
    case CORE_UI_COLOR_TEXT_SECONDARY:
        return 0xB8C4D0u;
    case CORE_UI_COLOR_ACCENT_SOFT:
        return 0x2E4457u;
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
        return 22u;
    case CORE_UI_FONT_H1:
        return 36u;
    case CORE_UI_FONT_CAPTION:
        return 14u;
    case CORE_UI_FONT_LABEL_BOLD:
        return 16u;
    default:
        return 0u;
    }
}
