#include "nomi/ui.h"

static const core_ui_screen_info_t s_screen = {
    .width = 466,
    .height = 466,
    .safe_x = 43,
    .safe_y = 43,
    .safe_w = 380,
    .safe_h = 380,
    .round = true,
};

const core_ui_screen_info_t *core_ui_screen_info(void)
{
    return &s_screen;
}
