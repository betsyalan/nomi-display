#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_nvs_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

static int test_validation_and_name_limits(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    uint8_t buf[8];
    size_t len = sizeof buf;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "1234567890123456", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "1234567890123456", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(NULL, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", NULL, 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", buf, 0)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", buf,
                                       CORE_STORAGE_NVS_BLOB_MAX + 1u)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_erase(NULL, "nomi_cfg", "core")
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, "", "core")
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake.set_calls == 0 && fake.commit_calls == 0);
    return 0;
}

static int test_read_missing_and_buffer_too_small(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    TEST_ASSERT(fake_nvs_seed(&fake, "nomi_cfg", "core", "abcde", 5));
    uint8_t buf[8];
    size_t len = 8;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len) == ESP_OK);
    TEST_ASSERT(len == 5 && memcmp(buf, "abcde", 5) == 0);
    memset(buf, 0xEE, sizeof buf);
    len = 3;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 5);
    for (size_t i = 0; i < sizeof buf; ++i) {
        TEST_ASSERT(buf[i] == 0xEE);
    }
    len = 8;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "missing", buf, &len)
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_write_erase_commit_and_errors(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "abc", 3) == ESP_OK);
    TEST_ASSERT(fake.set_calls == 1 && fake.commit_calls == 1);
    TEST_ASSERT(fake_nvs_equal(&fake, "nomi_cfg", "core", "abc", 3));
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, "nomi_cfg", "core") == ESP_OK);
    TEST_ASSERT(fake.erase_calls == 1 && fake.commit_calls == 2);
    TEST_ASSERT(fake_nvs_absent(&fake, "nomi_cfg", "core"));
    fake.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "new", 3)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake.commit_calls == 2);
    fake.fail_set = ESP_OK;
    fake.fail_commit = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "new", 3)
                == ESP_ERR_NOMI_STORAGE_IO);
    fake.fail_commit = ESP_OK;
    fake.fail_get = ESP_ERR_NOMI_STORAGE_IO;
    size_t len = 8;
    uint8_t buf[8];
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_STORAGE_IO);
    fake.fail_get = ESP_OK;
    fake.fail_erase = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, "nomi_cfg", "core")
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake.commit_calls == 3);
    return 0;
}

static int test_exact_name_key_lengths_are_accepted(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    const char *name = "123456789012345";
    const char *key = "abcdefghijklmno";
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, name, key, "x", 1) == ESP_OK);
    uint8_t buf[1];
    size_t len = sizeof buf;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, name, key, buf, &len) == ESP_OK);
    TEST_ASSERT(len == 1 && buf[0] == 'x');
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, name, key) == ESP_OK);
    TEST_ASSERT(fake_nvs_absent(&fake, name, key));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_validation_and_name_limits", test_validation_and_name_limits},
        {"test_read_missing_and_buffer_too_small",
         test_read_missing_and_buffer_too_small},
        {"test_write_erase_commit_and_errors", test_write_erase_commit_and_errors},
        {"test_exact_name_key_lengths_are_accepted",
         test_exact_name_key_lengths_are_accepted},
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
    printf("OK: test_core_storage_nvs\n");
    return 0;
}
