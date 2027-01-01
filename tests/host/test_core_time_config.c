#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_nvs_backend.h"
#include "fake_time_port.h"
#include "nomi/config_internal.h"
#include "nomi/time_config.h"
#include "nomi/time_internal.h"
#include "test_support.h"

static fake_nvs_backend_t s_nvs;
static fake_time_port_t s_fake;

static int configure_core(void)
{
    fake_nvs_init(&s_nvs);
    core_config_config_t config = {.nvs = &s_nvs.backend};
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}

static int configure_time(void)
{
    core_time_service_shutdown();
    core_time_config_unbind();
    fake_time_port_init(&s_fake);
    TEST_ASSERT(core_time_service_init(&s_fake.port) == ESP_OK);
    return 0;
}

static int test_bind_requires_config(void)
{
    TEST_ASSERT(configure_time() == 0);
    TEST_ASSERT(core_time_config_bind() == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_bind_and_timezone_patch(void)
{
    TEST_ASSERT(configure_core() == 0);
    TEST_ASSERT(configure_time() == 0);
    TEST_ASSERT(core_time_config_bind() == ESP_OK);
    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    core_time_service_on_sync_result(true, 1707523200LL, ESP_OK);

    core_time_local_t local = {0};
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.valid && local.utc_offset_sec == 28800);
    TEST_ASSERT(local.hour == 8);

    core_config_value_t timezone = {.id = "timezone", .type = CORE_CFG_TYPE_ENUM,
                                    .s = "UTC"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &timezone, 1, &result) == ESP_OK);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.utc_offset_sec == 0);
    TEST_ASSERT(local.hour == 0);

    core_time_config_unbind();
    timezone.s = "Asia/Shanghai";
    TEST_ASSERT(core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, &timezone, 1, &result) == ESP_OK);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.utc_offset_sec == 0);
    TEST_ASSERT(local.hour == 0);

    TEST_ASSERT(core_time_config_bind() == ESP_OK);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.utc_offset_sec == 28800);
    TEST_ASSERT(local.hour == 8);
    core_time_config_unbind();
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_bind_requires_config", test_bind_requires_config},
        {"test_bind_and_timezone_patch", test_bind_and_timezone_patch},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    core_time_config_unbind();
    core_time_service_shutdown();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_time_config\n");
    return 0;
}
