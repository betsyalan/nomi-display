#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "fake_power_port.h"
#include "nomi/power.h"
#include "test_support.h"

static int test_init_failure_disables_shutdown_but_restart_works(void)
{
    fake_power_port_reset();
    fake_power_port_set_init(ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_power_init() == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(!core_power_shutdown_available());
    TEST_ASSERT(core_power_shutdown() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fake_power_port_shutdown_calls() == 0);
    TEST_ASSERT(core_power_restart() == ESP_OK);
    TEST_ASSERT(fake_power_port_restart_calls() == 1);
    return 0;
}

static int test_shutdown_success_and_error_propagation(void)
{
    fake_power_port_reset();
    TEST_ASSERT(core_power_init() == ESP_OK);
    TEST_ASSERT(core_power_shutdown_available());
    TEST_ASSERT(core_power_shutdown() == ESP_OK);
    TEST_ASSERT(fake_power_port_shutdown_calls() == 1);

    fake_power_port_set_shutdown_result(ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(core_power_shutdown() == ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(fake_power_port_shutdown_calls() == 2);

    fake_power_port_set_available(false);
    TEST_ASSERT(!core_power_shutdown_available());
    TEST_ASSERT(core_power_shutdown() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fake_power_port_shutdown_calls() == 2);
    return 0;
}

static int test_restart_error_propagation(void)
{
    fake_power_port_reset();
    TEST_ASSERT(core_power_init() == ESP_OK);
    fake_power_port_set_restart_result(ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(core_power_restart() == ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(fake_power_port_restart_calls() == 1);

    fake_power_port_reset();
    fake_power_port_set_init(ESP_ERR_NOMI_UNAVAILABLE);
    fake_power_port_set_restart_result(ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_power_init() == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_power_restart() == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(fake_power_port_restart_calls() == 1);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_init_failure_disables_shutdown_but_restart_works",
         test_init_failure_disables_shutdown_but_restart_works},
        {"test_shutdown_success_and_error_propagation",
         test_shutdown_success_and_error_propagation},
        {"test_restart_error_propagation", test_restart_error_propagation},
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
    printf("OK: test_core_power\n");
    return 0;
}
