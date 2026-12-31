#include <stdint.h>
#include <stdio.h>

#include "nomi/ui_theme_table.h"
#include "test_support.h"

static int test_color_roles(void)
{
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_BG) == 0x000000u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_TEXT) == 0xF2F6FAu);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_TEXT_MUTED) == 0x7F8C9Au);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_ACCENT) == 0x8FC7F5u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_SURFACE) == 0x0A1016u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_DANGER) == 0xE88A8Au);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_SUCCESS) == 0x86CFA8u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_WARNING) == 0xE8BE82u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_SURFACE_RAISED) == 0x111A23u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_BORDER) == 0x1D2A36u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_TEXT_SECONDARY) == 0xB8C4D0u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_ACCENT_SOFT) == 0x2E4457u);
    TEST_ASSERT(core_ui_theme_rgb((core_ui_color_role_t)99) == 0u);
    return 0;
}

static int test_font_sizes(void)
{
    TEST_ASSERT(core_ui_theme_font_size(CORE_UI_FONT_BODY) == 16u);
    TEST_ASSERT(core_ui_theme_font_size(CORE_UI_FONT_TITLE) == 20u);
    TEST_ASSERT(core_ui_theme_font_size(CORE_UI_FONT_H1) == 32u);
    TEST_ASSERT(core_ui_theme_font_size(CORE_UI_FONT_CAPTION) == 14u);
    TEST_ASSERT(core_ui_theme_font_size(CORE_UI_FONT_LABEL_BOLD) == 16u);
    TEST_ASSERT(core_ui_theme_font_size((core_ui_font_role_t)99) == 0u);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_color_roles", test_color_roles},
        {"test_font_sizes", test_font_sizes},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_ui_theme\n");
    return 0;
}
