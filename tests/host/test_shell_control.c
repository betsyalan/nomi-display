#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_nvs_backend.h"
#include "nomi/config_internal.h"
#include "nomi/shell_control.h"
#include "test_support.h"

static fake_nvs_backend_t nvs;

typedef struct {
    int calls;
    uint8_t percents[8];
    esp_err_t results[8];
    size_t result_count;
} fake_display_t;

static esp_err_t fake_set_brightness(uint8_t percent, void *ctx)
{
    fake_display_t *display = ctx;
    int index = display->calls;
    display->calls += 1;
    if (index < 8) {
        display->percents[index] = percent;
    }
    if (index >= 0 && (size_t)index < display->result_count
        && (size_t)index < 8) {
        return display->results[index];
    }
    return ESP_OK;
}

static int fresh_core(void)
{
    fake_nvs_init(&nvs);
    core_config_config_t config = {.nvs = &nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static uint32_t config_text(const char *id, char *out, size_t out_size)
{
    size_t len = out_size;
    return (uint32_t)core_config_get_core_enum(id, out, &len);
}

static int test_shell_enums_map_to_config_and_cycle(void)
{
    static const char *const brightness_values[] = {
        "percent_20", "percent_40", "percent_60", "percent_80", "percent_100"};
    static const uint8_t percents[] = {20, 40, 60, 80, 100};
    for (int i = 0; i < 5; ++i) {
        shell_brightness_t level = (shell_brightness_t)i;
        TEST_ASSERT(shell_brightness_from_config(brightness_values[i]) == level);
        TEST_ASSERT(strcmp(shell_brightness_config_value(level),
                           brightness_values[i]) == 0);
        TEST_ASSERT(shell_brightness_percent(level) == percents[i]);
    }
    TEST_ASSERT(shell_brightness_from_config("20") == SHELL_BRIGHTNESS_100);
    TEST_ASSERT(shell_brightness_from_config(NULL) == SHELL_BRIGHTNESS_100);
    TEST_ASSERT(strcmp(shell_brightness_config_value((shell_brightness_t)99),
                       "percent_100") == 0);
    TEST_ASSERT(shell_brightness_percent((shell_brightness_t)99) == 100);
    TEST_ASSERT(shell_brightness_adjust(SHELL_BRIGHTNESS_20, -1)
                == SHELL_BRIGHTNESS_20);
    TEST_ASSERT(shell_brightness_adjust(SHELL_BRIGHTNESS_100, 1)
                == SHELL_BRIGHTNESS_100);
    TEST_ASSERT(shell_brightness_adjust(SHELL_BRIGHTNESS_40, 1)
                == SHELL_BRIGHTNESS_60);
    TEST_ASSERT(shell_brightness_adjust(SHELL_BRIGHTNESS_60, -1)
                == SHELL_BRIGHTNESS_40);

    static const char *const timeout_values[] = {
        "off", "seconds_60", "seconds_120", "seconds_300"};
    static const uint32_t seconds[] = {0, 60, 120, 300};
    for (int i = 0; i < 4; ++i) {
        shell_screen_off_t level = (shell_screen_off_t)i;
        TEST_ASSERT(shell_screen_off_from_config(timeout_values[i]) == level);
        TEST_ASSERT(strcmp(shell_screen_off_config_value(level),
                           timeout_values[i]) == 0);
        TEST_ASSERT(shell_screen_off_seconds(level) == seconds[i]);
    }
    TEST_ASSERT(shell_screen_off_from_config("60") == SHELL_SCREEN_OFF_NEVER);
    TEST_ASSERT(shell_screen_off_from_config(NULL) == SHELL_SCREEN_OFF_NEVER);
    TEST_ASSERT(shell_screen_off_adjust(SHELL_SCREEN_OFF_NEVER, -1)
                == SHELL_SCREEN_OFF_300);
    TEST_ASSERT(shell_screen_off_adjust(SHELL_SCREEN_OFF_300, 1)
                == SHELL_SCREEN_OFF_NEVER);
    TEST_ASSERT(shell_screen_off_adjust(SHELL_SCREEN_OFF_60, -1)
                == SHELL_SCREEN_OFF_NEVER);
    TEST_ASSERT(shell_screen_off_adjust(SHELL_SCREEN_OFF_120, 1)
                == SHELL_SCREEN_OFF_300);

    TEST_ASSERT(shell_language_from_config("en-US") == SHELL_LANGUAGE_EN_US);
    TEST_ASSERT(shell_language_from_config("zh-CN") == SHELL_LANGUAGE_ZH_CN);
    TEST_ASSERT(shell_language_from_config("fr-FR") == SHELL_LANGUAGE_ZH_CN);
    TEST_ASSERT(shell_language_from_config(NULL) == SHELL_LANGUAGE_ZH_CN);
    TEST_ASSERT(strcmp(shell_language_config_value(SHELL_LANGUAGE_EN_US),
                       "en-US") == 0);
    TEST_ASSERT(strcmp(shell_language_config_value(SHELL_LANGUAGE_ZH_CN),
                       "zh-CN") == 0);
    TEST_ASSERT(shell_language_toggle(SHELL_LANGUAGE_ZH_CN)
                == SHELL_LANGUAGE_EN_US);
    TEST_ASSERT(shell_language_toggle(SHELL_LANGUAGE_EN_US)
                == SHELL_LANGUAGE_ZH_CN);
    return 0;
}

static int test_page_back_targets(void)
{
    TEST_ASSERT(shell_page_back(SHELL_PAGE_ROOT) == SHELL_PAGE_ROOT);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_CONTROL) == SHELL_PAGE_ROOT);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_SETTINGS) == SHELL_PAGE_ROOT);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_POWER) == SHELL_PAGE_ROOT);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_LANGUAGE) == SHELL_PAGE_SETTINGS);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_SCREEN_OFF) == SHELL_PAGE_SETTINGS);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_APPS) == SHELL_PAGE_SETTINGS);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_CONFIRM_RESTART) == SHELL_PAGE_POWER);
    TEST_ASSERT(shell_page_back(SHELL_PAGE_CONFIRM_SHUTDOWN) == SHELL_PAGE_POWER);
    return 0;
}

static int test_brightness_apply_persist_and_rollback(void)
{
    TEST_ASSERT(fresh_core() == 0);
    fake_display_t display = {0};
    shell_display_port_t port = {.set_brightness = fake_set_brightness,
                                 .ctx = &display};
    shell_brightness_t applied = SHELL_BRIGHTNESS_20;
    shell_brightness_t readback = SHELL_BRIGHTNESS_20;

    TEST_ASSERT(shell_control_set_brightness(&port, SHELL_BRIGHTNESS_60,
                                             &applied) == ESP_OK);
    TEST_ASSERT(applied == SHELL_BRIGHTNESS_60);
    TEST_ASSERT(display.calls == 1 && display.percents[0] == 60);
    TEST_ASSERT(shell_control_read_brightness(&readback) == ESP_OK
                && readback == SHELL_BRIGHTNESS_60);
    char value[24];
    TEST_ASSERT(config_text("display_brightness", value, sizeof value) == ESP_OK
                && strcmp(value, "percent_60") == 0);

    display.results[1] = ESP_ERR_NOMI_TIMEOUT;
    display.result_count = 2;
    size_t saved_calls = nvs.set_calls;
    TEST_ASSERT(shell_control_set_brightness(&port, SHELL_BRIGHTNESS_80,
                                             &applied) == ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(applied == SHELL_BRIGHTNESS_60);
    TEST_ASSERT(display.calls == 2 && display.percents[1] == 80);
    TEST_ASSERT(nvs.set_calls == saved_calls);
    TEST_ASSERT(shell_control_read_brightness(&readback) == ESP_OK
                && readback == SHELL_BRIGHTNESS_60);

    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(shell_control_set_brightness(&port, SHELL_BRIGHTNESS_80,
                                             &applied) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(applied == SHELL_BRIGHTNESS_60);
    TEST_ASSERT(display.calls == 4);
    TEST_ASSERT(display.percents[2] == 80 && display.percents[3] == 60);
    TEST_ASSERT(shell_control_read_brightness(&readback) == ESP_OK
                && readback == SHELL_BRIGHTNESS_60);
    nvs.fail_set = ESP_OK;
    return 0;
}

static int test_language_and_timeout_persist_failures_keep_old(void)
{
    TEST_ASSERT(fresh_core() == 0);
    shell_screen_off_t timeout = SHELL_SCREEN_OFF_300;
    shell_language_t language = SHELL_LANGUAGE_EN_US;
    TEST_ASSERT(shell_control_read_screen_off(&timeout) == ESP_OK
                && timeout == SHELL_SCREEN_OFF_NEVER);
    TEST_ASSERT(shell_control_read_language(&language) == ESP_OK
                && language == SHELL_LANGUAGE_ZH_CN);

    TEST_ASSERT(shell_control_set_screen_off(SHELL_SCREEN_OFF_120, &timeout)
                == ESP_OK);
    TEST_ASSERT(timeout == SHELL_SCREEN_OFF_120);
    TEST_ASSERT(shell_control_read_screen_off(&timeout) == ESP_OK
                && timeout == SHELL_SCREEN_OFF_120);
    char value[24];
    TEST_ASSERT(config_text("screen_off_timeout", value, sizeof value) == ESP_OK
                && strcmp(value, "seconds_120") == 0);
    TEST_ASSERT(shell_control_set_language(SHELL_LANGUAGE_EN_US, &language)
                == ESP_OK);
    TEST_ASSERT(language == SHELL_LANGUAGE_EN_US);
    TEST_ASSERT(shell_control_read_language(&language) == ESP_OK
                && language == SHELL_LANGUAGE_EN_US);
    TEST_ASSERT(config_text("language", value, sizeof value) == ESP_OK
                && strcmp(value, "en-US") == 0);

    nvs.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(shell_control_set_screen_off(SHELL_SCREEN_OFF_300, &timeout)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(timeout == SHELL_SCREEN_OFF_120);
    TEST_ASSERT(shell_control_read_screen_off(&timeout) == ESP_OK
                && timeout == SHELL_SCREEN_OFF_120);
    TEST_ASSERT(shell_control_set_language(SHELL_LANGUAGE_ZH_CN, &language)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(language == SHELL_LANGUAGE_EN_US);
    TEST_ASSERT(shell_control_read_language(&language) == ESP_OK
                && language == SHELL_LANGUAGE_EN_US);
    nvs.fail_set = ESP_OK;
    return 0;
}

static int test_auto_off_predicate_handles_pressed_disabled_and_wrap(void)
{
    TEST_ASSERT(!shell_control_should_sleep(60000, 0, 0, false, true));
    TEST_ASSERT(!shell_control_should_sleep(60000, 0, 60, false, false));
    TEST_ASSERT(!shell_control_should_sleep(60000, 0, 60, true, true));
    TEST_ASSERT(!shell_control_should_sleep(59999, 0, 60, false, true));
    TEST_ASSERT(shell_control_should_sleep(60000, 0, 60, false, true));
    TEST_ASSERT(shell_control_should_sleep(60001, 0, 60, false, true));
    TEST_ASSERT(!shell_control_should_sleep(0x00000100u, 0xFFFFFF00u, 1,
                                            false, true));
    TEST_ASSERT(shell_control_should_sleep(0x00000400u, 0xFFFFFF00u, 1,
                                           false, true));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_shell_enums_map_to_config_and_cycle",
         test_shell_enums_map_to_config_and_cycle},
        {"test_page_back_targets", test_page_back_targets},
        {"test_brightness_apply_persist_and_rollback",
         test_brightness_apply_persist_and_rollback},
        {"test_language_and_timeout_persist_failures_keep_old",
         test_language_and_timeout_persist_failures_keep_old},
        {"test_auto_off_predicate_handles_pressed_disabled_and_wrap",
         test_auto_off_predicate_handles_pressed_disabled_and_wrap},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_shell_control\n");
    return 0;
}
