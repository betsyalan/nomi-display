#include <assert.h>

#include "nomi/ui.h"
#include "nomi/ui_theme.h"
#include "nomi/ui_theme_table.h"

LV_FONT_DECLARE(nomi_font_caption_14)
LV_FONT_DECLARE(nomi_font_body_16)
LV_FONT_DECLARE(nomi_font_label_bold_16)
LV_FONT_DECLARE(nomi_font_title_22)
LV_FONT_DECLARE(nomi_font_h1_36)

const lv_font_t *core_ui_font(core_ui_font_role_t role)
{
    assert(core_ui_is_ui_task());
    switch (role) {
    case CORE_UI_FONT_BODY:
        return &nomi_font_body_16;
    case CORE_UI_FONT_TITLE:
        return &nomi_font_title_22;
    case CORE_UI_FONT_H1:
        return &nomi_font_h1_36;
    case CORE_UI_FONT_CAPTION:
        return &nomi_font_caption_14;
    case CORE_UI_FONT_LABEL_BOLD:
        return &nomi_font_label_bold_16;
    default:
        return NULL;
    }
}

lv_color_t core_ui_color(core_ui_color_role_t role)
{
    assert(core_ui_is_ui_task());
    if (role < CORE_UI_COLOR_BG || role > CORE_UI_COLOR_ACCENT_SOFT) {
        role = CORE_UI_COLOR_TEXT;
    }
    return lv_color_hex(core_ui_theme_rgb(role));
}
