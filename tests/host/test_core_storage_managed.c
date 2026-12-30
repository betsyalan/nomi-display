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

static esp_err_t validate_any(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)len;
    (void)ctx;
    return ESP_OK;
}

typedef struct {
    const char *expected;
    size_t len;
    int calls;
} validate_spy_t;

static esp_err_t validate_spy(const uint8_t *data, size_t len, void *ctx)
{
    validate_spy_t *spy = ctx;
    spy->calls += 1;
    if (len != spy->len || (len > 0 && memcmp(data, spy->expected, len) != 0)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return ESP_OK;
}

typedef struct {
    int calls;
    int fail_at;
} validate_count_t;

static esp_err_t validate_reject_nth(const uint8_t *data, size_t len, void *ctx)
{
    validate_count_t *state = ctx;
    (void)data;
    (void)len;
    state->calls += 1;
    return state->calls == state->fail_at ? ESP_ERR_NOMI_VALIDATION : ESP_OK;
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
    core_storage_file_t bad = file;
    core_storage_backend_t broken_backend = fake.backend;
    broken_backend.rename_file = NULL;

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
    bad.path = NULL;
    TEST_ASSERT(core_storage_managed_write(&bad, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.path = "";
    TEST_ASSERT(core_storage_managed_write(&bad, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.max_size = 0;
    TEST_ASSERT(core_storage_managed_write(&bad, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.backend = &broken_backend;
    TEST_ASSERT(core_storage_managed_write(&bad, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.backend = NULL;
    TEST_ASSERT(core_storage_managed_write(&bad, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, NULL, sizeof io_buf)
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

static int test_write_rejects_aliased_buffers(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "olddata", 7));
    char shared[32];
    memset(shared, 'x', sizeof shared);
    memcpy(shared, "newdata", 7);
    TEST_ASSERT(core_storage_managed_write(&file, shared, 7, shared, sizeof shared)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "olddata", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    TEST_ASSERT(core_storage_managed_write(&file, shared + 4, 7, shared, 16)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "olddata", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_rejects_invalid_arguments(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    core_storage_file_t bad = file;
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(core_storage_managed_load(NULL, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_load(&file, NULL, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, NULL, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    bad.validate = NULL;
    TEST_ASSERT(core_storage_managed_load(&bad, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.max_size = 0;
    TEST_ASSERT(core_storage_managed_load(&bad, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    bad = file;
    bad.path = "";
    TEST_ASSERT(core_storage_managed_load(&bad, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    return 0;
}

static int test_accepts_zero_length_data_when_validator_does(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_any);
    const char empty[] = "";
    TEST_ASSERT(core_storage_managed_write(&file, empty, 0, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "", 0));
    return 0;
}

static int test_accepts_exact_max_size(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    char data[TEST_MAX_SIZE];
    memset(data, 'x', sizeof data);
    TEST_ASSERT(core_storage_managed_write(&file, data, TEST_MAX_SIZE, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", data,
                                   TEST_MAX_SIZE));
    return 0;
}

static int test_path_length_boundary(void)
{
    fixture_reset();
    char path247[248];
    memset(path247, 'a', sizeof(path247) - 1);
    path247[sizeof(path247) - 1] = '\0';
    core_storage_file_t file = make_file(path247, validate_nonempty);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, path247, "new", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    return 0;
}

static int test_validation_callback_receives_data_and_length(void)
{
    fixture_reset();
    validate_spy_t spy = {"new", 3, 0};
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_spy);
    file.validate_ctx = &spy;
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(spy.calls == 2);
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(spy.calls == 3);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "new", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    return 0;
}

static int test_load_returns_not_found_when_no_file_exists(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_readback_size_mismatch_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    fake_storage_truncate_next_write(&fake, 2);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_readback_read_error_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_readback_short_count_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    fake_storage_short_read_next(&fake);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_readback_validator_failure_removes_tmp(void)
{
    fixture_reset();
    validate_count_t state = {0, 3};
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_reject_nth);
    file.validate_ctx = &state;
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(state.calls == 3);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_candidate_writeback_error_keeps_candidates(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_FULL, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    return 0;
}

static int test_load_main_size_error_does_not_mutate(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FILE_SIZE,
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

static int test_load_skips_tmp_size_error_and_uses_bak(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FILE_SIZE,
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

static int test_load_ignores_tmp_cleanup_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "stale", 5));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 4);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "stale", 5));
    return 0;
}

static int test_load_ignores_corrupt_cleanup_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.corrupt", "prior", 5));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/config.json.corrupt",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt", "", 0));
    return 0;
}

static int test_load_main_short_read_returns_io_without_mutation(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    fake_storage_short_read_next(&fake);
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_load_backend_validation_error_on_main_returns_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_load_backend_validation_error_on_candidate_returns_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    return 0;
}

static int test_fake_corrupt_flag_survives_failed_write(void)
{
    fixture_reset();
    const uint8_t data[] = {'g', 'o', 'o', 'd'};
    const uint8_t expected[] = {'g', 'o', 'o', (uint8_t)('d' ^ 0xff)};
    fake_storage_corrupt_next_write(&fake);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE, "/data/fail",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(fake.backend.write_file(fake.backend.ctx, "/data/fail", data,
                                        sizeof data) == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/fail", data, sizeof data));
    TEST_ASSERT(fake.backend.write_file(fake.backend.ctx, "/data/ok", data,
                                        sizeof data) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/ok", expected, sizeof expected));
    TEST_ASSERT(fake.backend.write_file(fake.backend.ctx, "/data/clean", data,
                                        sizeof data) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/clean", data, sizeof data));
    return 0;
}

static int test_load_backend_validation_error_from_file_size_returns_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FILE_SIZE,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));

    fixture_reset();
    file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FILE_SIZE,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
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
        {"test_write_rejects_aliased_buffers", test_write_rejects_aliased_buffers},
        {"test_load_rejects_invalid_arguments", test_load_rejects_invalid_arguments},
        {"test_accepts_zero_length_data_when_validator_does",
         test_accepts_zero_length_data_when_validator_does},
        {"test_accepts_exact_max_size", test_accepts_exact_max_size},
        {"test_path_length_boundary", test_path_length_boundary},
        {"test_validation_callback_receives_data_and_length",
         test_validation_callback_receives_data_and_length},
        {"test_load_returns_not_found_when_no_file_exists",
         test_load_returns_not_found_when_no_file_exists},
        {"test_readback_size_mismatch_removes_tmp", test_readback_size_mismatch_removes_tmp},
        {"test_readback_read_error_removes_tmp", test_readback_read_error_removes_tmp},
        {"test_readback_short_count_removes_tmp", test_readback_short_count_removes_tmp},
        {"test_readback_validator_failure_removes_tmp",
         test_readback_validator_failure_removes_tmp},
        {"test_candidate_writeback_error_keeps_candidates",
         test_candidate_writeback_error_keeps_candidates},
        {"test_load_main_size_error_does_not_mutate",
         test_load_main_size_error_does_not_mutate},
        {"test_load_skips_tmp_size_error_and_uses_bak",
         test_load_skips_tmp_size_error_and_uses_bak},
        {"test_load_ignores_tmp_cleanup_error", test_load_ignores_tmp_cleanup_error},
        {"test_load_ignores_corrupt_cleanup_error", test_load_ignores_corrupt_cleanup_error},
        {"test_load_main_short_read_returns_io_without_mutation",
         test_load_main_short_read_returns_io_without_mutation},
        {"test_load_backend_validation_error_on_main_returns_error",
         test_load_backend_validation_error_on_main_returns_error},
        {"test_load_backend_validation_error_on_candidate_returns_error",
         test_load_backend_validation_error_on_candidate_returns_error},
        {"test_fake_corrupt_flag_survives_failed_write",
         test_fake_corrupt_flag_survives_failed_write},
        {"test_load_backend_validation_error_from_file_size_returns_error",
         test_load_backend_validation_error_from_file_size_returns_error},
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
