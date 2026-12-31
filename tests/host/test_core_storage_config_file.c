#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_FREE_BYTES (3u * 1024u * 1024u)

static fake_storage_backend_t fake;
static uint8_t work_buf[CORE_STORAGE_APP_FILE_MAX];
static uint8_t write_buf[CORE_STORAGE_APP_CONFIG_FILE_MAX + 1u];

static bool always_registered(const char *app_id, void *ctx)
{
    (void)app_id;
    (void)ctx;
    return true;
}

static esp_err_t accept_any(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)len;
    (void)ctx;
    return ESP_OK;
}

static core_storage_config_t make_config(void)
{
    core_storage_config_t config = {0};
    config.backend = &fake.backend;
    config.work_buf = work_buf;
    config.work_buf_size = sizeof work_buf;
    config.app_registered = always_registered;
    return config;
}

static int fixture_reset(void)
{
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, TEST_FREE_BYTES);
    core_storage_config_t config = make_config();
    return core_storage_configure(&config) == ESP_OK ? 0 : 1;
}

static int test_config_file_requires_storage_and_validates_args(void)
{
    size_t len = 16;
    uint8_t buf[16];
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_NOT_READY);
    /* NOT_READY 必须先于 fixture_reset 断言：配置后合法写入不再返回 NOT_READY。 */
    TEST_ASSERT(core_storage_app_config_write("today", "x", 1, accept_any, NULL)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_app_config_load("bad id", accept_any, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_load("today", NULL, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, NULL,
                                             sizeof buf, &len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, buf, sizeof buf,
                                             NULL, &source) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, buf, sizeof buf,
                                             &len, NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", NULL, 1, accept_any, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", "x", 1, NULL, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", work_buf, 1, accept_any, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", write_buf,
                                              CORE_STORAGE_APP_CONFIG_FILE_MAX + 1u,
                                              accept_any, NULL) == ESP_ERR_NOMI_QUOTA);
    len = sizeof buf;
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, buf, sizeof buf,
                                             &len, &source)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    uint8_t big[CORE_STORAGE_APP_CONFIG_FILE_MAX];
    len = sizeof big;
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, big, sizeof big,
                                             &len, &source) == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_config_file_write_load_recovery_and_generation(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_app_config_write("today", "{\"a\":1}", 7, accept_any, NULL)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json",
                                   "{\"a\":1}", 7));
    TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/apps/today") == 0);
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    uint8_t out[CORE_STORAGE_APP_CONFIG_FILE_MAX];
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, out, sizeof out,
                                             &len, &source) == ESP_OK);
    TEST_ASSERT(len == 7 && source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(memcmp(out, "{\"a\":1}", 7) == 0);
    /* 写入失败不改主文件，且不留下新 .tmp */
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES + 6);
    TEST_ASSERT(core_storage_app_config_write("today", "{\"a\":2}", 7, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json",
                                   "{\"a\":1}", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    /* 恢复顺序先于空间检查：合法 .tmp 在空间不足的写失败后仍恢复为主文件 */
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "old", 3));
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES + 2);
    TEST_ASSERT(core_storage_app_config_write("today", "new", 3, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_config_file_load_recovery_sources(void)
{
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    uint8_t out[CORE_STORAGE_APP_CONFIG_FILE_MAX];

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "stale", 5));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, out, sizeof out,
                                             &len, &source) == ESP_OK);
    TEST_ASSERT(len == 4 && source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, out, sizeof out,
                                             &len, &source) == ESP_OK);
    TEST_ASSERT(len == 3 && source == CORE_STORAGE_RECOVERY_SOURCE_TMP);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "new", 3));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, out, sizeof out,
                                             &len, &source) == ESP_OK);
    TEST_ASSERT(len == 3 && source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    return 0;
}

static int test_config_file_write_backend_errors(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FREE_SPACE, "/data",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_app_config_write("today", "new", 3, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));

    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_ENSURE_DIR,
                                  "/data/apps/today", ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_app_config_write("today", "new", 3, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_config_file_requires_storage_and_validates_args",
         test_config_file_requires_storage_and_validates_args},
        {"test_config_file_write_load_recovery_and_generation",
         test_config_file_write_load_recovery_and_generation},
        {"test_config_file_load_recovery_sources",
         test_config_file_load_recovery_sources},
        {"test_config_file_write_backend_errors", test_config_file_write_backend_errors},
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
    printf("OK: test_core_storage_config_file\n");
    return 0;
}
