#include <stdint.h>
#include <stdio.h>

#include "nomi/ui_theme_table.h"
#include "test_support.h"

static int test_color_roles(void)
{
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_BG) == 0x000000u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_TEXT) == 0xF2F7FAu);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_TEXT_MUTED) == 0x97A9B8u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_ACCENT) == 0x5DA9FFu);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_SURFACE) == 0x0E2233u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_DANGER) == 0xFF6B6Bu);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_SUCCESS) == 0x7EE787u);
    TEST_ASSERT(core_ui_theme_rgb(CORE_UI_COLOR_WARNING) == 0xFFB86Bu);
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
