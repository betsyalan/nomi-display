#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_MAX_SIZE 16

static fake_storage_backend_t fake;
static uint8_t io_buf[TEST_MAX_SIZE];
static size_t out_len;
static core_storage_recovery_source_t source;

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
    out_len = 999;
    source = CORE_STORAGE_RECOVERY_SOURCE_MAIN;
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

static int test_readback_mismatch_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    fake_storage_corrupt_next_write(&fake);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_tmp_write_error_preserves_main(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_FULL, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_backup_remove_error_leaves_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "older", 5));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/config.json.bak",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "older", 5));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_main_rename_error_preserves_main(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_final_rename_error_restores_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    return 0;
}

static int test_final_rename_and_restore_errors_leave_recoverable_state(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.bak",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    return 0;
}

static int test_load_uses_main_and_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "stale", 5));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 4);
    TEST_ASSERT(memcmp(io_buf, "main", 4) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_recovers_tmp_before_bak(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "new", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_TMP);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_recovers_bak_when_tmp_invalid(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt", "", 0));
    return 0;
}

static int test_load_no_valid_file_preserves_one_corrupt(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.corrupt", "prior", 5));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt", "", 0));
    return 0;
}

static int test_load_main_read_error_does_not_mutate(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_load_skips_unreadable_tmp_and_uses_bak(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_propagates_candidate_io_if_no_valid(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    return 0;
}

static int test_load_recovers_when_corrupt_preserve_rename_fails(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_rejects_insufficient_capacity(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, TEST_MAX_SIZE - 1, &out_len, &source)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    return 0;
}

static int test_write_recovers_pending_tmp_before_commit(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "pending", 7));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "newest", 6, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "newest", 6));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "pending", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_write_aborts_when_existing_state_read_errors(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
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
        {"test_readback_mismatch_removes_tmp", test_readback_mismatch_removes_tmp},
        {"test_tmp_write_error_preserves_main", test_tmp_write_error_preserves_main},
        {"test_backup_remove_error_leaves_backup", test_backup_remove_error_leaves_backup},
        {"test_main_rename_error_preserves_main", test_main_rename_error_preserves_main},
        {"test_final_rename_error_restores_backup", test_final_rename_error_restores_backup},
        {"test_final_rename_and_restore_errors_leave_recoverable_state",
         test_final_rename_and_restore_errors_leave_recoverable_state},
        {"test_load_uses_main_and_removes_tmp", test_load_uses_main_and_removes_tmp},
        {"test_load_recovers_tmp_before_bak", test_load_recovers_tmp_before_bak},
        {"test_load_recovers_bak_when_tmp_invalid", test_load_recovers_bak_when_tmp_invalid},
        {"test_load_no_valid_file_preserves_one_corrupt",
         test_load_no_valid_file_preserves_one_corrupt},
        {"test_load_main_read_error_does_not_mutate", test_load_main_read_error_does_not_mutate},
        {"test_load_skips_unreadable_tmp_and_uses_bak",
         test_load_skips_unreadable_tmp_and_uses_bak},
        {"test_load_propagates_candidate_io_if_no_valid",
         test_load_propagates_candidate_io_if_no_valid},
        {"test_load_recovers_when_corrupt_preserve_rename_fails",
         test_load_recovers_when_corrupt_preserve_rename_fails},
        {"test_load_rejects_insufficient_capacity", test_load_rejects_insufficient_capacity},
        {"test_write_recovers_pending_tmp_before_commit",
         test_write_recovers_pending_tmp_before_commit},
        {"test_write_aborts_when_existing_state_read_errors",
         test_write_aborts_when_existing_state_read_errors},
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
