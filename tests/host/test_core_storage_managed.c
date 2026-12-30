#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_MAX_SIZE 16

static fake_storage_backend_t fake;
static uint8_t io_buf[TEST_MAX_SIZE];

static esp_err_t validate_nonempty(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)ctx;
    return len > 0 ? ESP_OK : ESP_ERR_NOMI_VALIDATION;
}

static esp_err_t validate_ok_only(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    return (len == 2 && memcmp(data, "ok", 2) == 0) ? ESP_OK
                                                    : ESP_ERR_NOMI_VALIDATION;
}

static core_storage_file_t make_file(const char *path,
                                     core_storage_validate_fn_t validate)
{
    core_storage_file_t file = {0};
    file.backend = &fake.backend;
    file.path = path;
    file.max_size = TEST_MAX_SIZE;
    file.validate = validate;
    file.validate_ctx = NULL;
    return file;
}

static void fixture_reset(void)
{
    fake_storage_init(&fake);
    memset(io_buf, 0, sizeof io_buf);
}

static int test_writes_new_file(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    const char data[] = "new";
    TEST_ASSERT(core_storage_managed_write(&file, data, 3, io_buf, sizeof io_buf) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", data, 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_overwrite_keeps_previous_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_write_validates_before_disk_io(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_ok_only);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "no", 2, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_write_rejects_invalid_arguments(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    core_storage_file_t no_validator = file;
    no_validator.validate = NULL;
    char long_path[249];
    memset(long_path, 'a', sizeof(long_path) - 1);
    long_path[sizeof(long_path) - 1] = '\0';
    core_storage_file_t long_file = file;
    long_file.path = long_path;

    TEST_ASSERT(core_storage_managed_write(NULL, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, NULL, 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&no_validator, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, "new", TEST_MAX_SIZE + 1, io_buf,
                                           sizeof io_buf) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, TEST_MAX_SIZE - 1)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(core_storage_managed_write(&long_file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_find(&fake, long_path) == NULL);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/today/config.json") == NULL);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_writes_new_file", test_writes_new_file},
        {"test_overwrite_keeps_previous_backup", test_overwrite_keeps_previous_backup},
        {"test_write_validates_before_disk_io", test_write_validates_before_disk_io},
        {"test_write_rejects_invalid_arguments", test_write_rejects_invalid_arguments},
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
    printf("OK: test_core_storage_managed\n");
    return 0;
}
