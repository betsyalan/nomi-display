#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_WORK_BUF_SIZE CORE_STORAGE_APP_FILE_MAX
#define TEST_FREE_BYTES (3u * 1024u * 1024u)

static fake_storage_backend_t fake;
static uint8_t work_buf[TEST_WORK_BUF_SIZE];
static uint8_t read_buf[TEST_WORK_BUF_SIZE];
static uint8_t write_buf[CORE_STORAGE_APP_FILE_MAX + 1u];
static const char *const registered_apps[] = {"today", "custom", NULL};

static bool app_is_registered(const char *app_id, void *ctx)
{
    const char *const *ids = (const char *const *)ctx;
    for (size_t i = 0; ids[i] != NULL; ++i) {
        if (strcmp(ids[i], app_id) == 0) {
            return true;
        }
    }
    return false;
}

static core_storage_config_t make_config(void)
{
    core_storage_config_t config = {0};
    config.backend = &fake.backend;
    config.work_buf = work_buf;
    config.work_buf_size = sizeof work_buf;
    config.app_registered = app_is_registered;
    config.app_registered_ctx = (void *)registered_apps;
    return config;
}

static int fixture_configure(size_t free_bytes)
{
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, free_bytes);
    core_storage_config_t config = make_config();
    return core_storage_configure(&config) == ESP_OK ? 0 : 1;
}

static int fixture_reset(void)
{
    return fixture_configure(TEST_FREE_BYTES);
}

static int configure_rejects_backend(const core_storage_backend_t *backend)
{
    core_storage_config_t bad = make_config();
    bad.backend = backend;
    return core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION;
}

static int test_requires_configure(void)
{
    size_t len = 8;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_read_file(NULL, CORE_STORAGE_AREA_STATE, "bad path", NULL, NULL)
                == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_configure_validates_and_preserves_previous(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "x", 1));
    core_storage_config_t bad = make_config();
    bad.backend = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.work_buf = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.work_buf_size = CORE_STORAGE_APP_FILE_MAX - 1;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.app_registered = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    core_storage_backend_t broken;
    broken = fake.backend;
    broken.file_size = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.read_file = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.write_file = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.remove_file = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.rename_file = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.dir_stats = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.ensure_dir = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    broken = fake.backend;
    broken.free_space = NULL;
    TEST_ASSERT(configure_rejects_backend(&broken));
    TEST_ASSERT(core_storage_configure(NULL) == ESP_ERR_NOMI_VALIDATION);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 1);
    return 0;
}

static int test_app_registration_gates_public_api(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("unknown", CORE_STORAGE_AREA_STATE, "a", read_buf,
                                       &len) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_storage_read_file("Today", CORE_STORAGE_AREA_STATE, "a", read_buf,
                                       &len) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_delete_file("unknown", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_read_copies_and_checks_capacity(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a/b.txt", "hello", 5));
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.txt", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 5);
    TEST_ASSERT(memcmp(read_buf, "hello", 5) == 0);
    len = 3;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.txt", read_buf,
                                       &len) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 5);
    return 0;
}

static int test_read_missing_zero_length_and_invalid_args(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    size_t len = sizeof read_buf;
    memset(read_buf, 'z', 16);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "missing", read_buf,
                                       &len) == ESP_ERR_NOMI_NOT_FOUND);
    for (size_t i = 0; i < 16; ++i) {
        TEST_ASSERT(read_buf[i] == 'z');
    }
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/empty", "", 0));
    len = 0;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "empty", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 0);
    len = 1;
    TEST_ASSERT(core_storage_read_file(NULL, CORE_STORAGE_AREA_STATE, "x", read_buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "x", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "x", read_buf, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", (core_storage_area_t)7, "x", read_buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "bad path",
                                       read_buf, &len) == ESP_ERR_NOMI_VALIDATION);
    size_t alias_len = sizeof work_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "x", work_buf,
                                       &alias_len) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_read_recovers_managed_file(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.bak", "old", 3));
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 3);
    TEST_ASSERT(memcmp(read_buf, "new", 3) == 0);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    return 0;
}

static int test_delete_removes_all_managed_variants(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.tmp", "tmp", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.bak", "bak", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.corrupt", "bad", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/other", "keep", 4));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a") == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.bak"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.corrupt"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/other", "keep", 4));
    return 0;
}

static int test_delete_missing_backup_only_and_backend_error(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_CACHE, "a")
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/a.bak", "old", 3));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_CACHE, "a") == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/cache/a.bak"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "main", 4));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/state/a",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "main", 4));
    return 0;
}

static int test_write_basic_and_nested_path(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', sizeof write_buf);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a/b.bin",
                                               write_buf, 5) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a/b.bin", write_buf, 5));
    TEST_ASSERT(fake.had_ensure_dir);
    TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/apps/today/state/a") == 0);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.bin", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 5);
    TEST_ASSERT(memcmp(read_buf, write_buf, 5) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_CACHE, "empty",
                                               write_buf, 0) == ESP_OK);
    TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/apps/today/cache") == 0);
    len = 0;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_CACHE, "empty", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 0);
    return 0;
}

static int test_write_overwrite_and_recovery_before_commit(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "old", 3)
                == ESP_OK);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "new", 3)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a.bak", "old", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/b.tmp", "pending", 7));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/b.bak", "old", 3));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "b", "newest", 6)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/b", "newest", 6));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/b.bak", "pending", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/b.tmp"));
    return 0;
}

static int test_write_rejects_invalid_args_and_single_file_limit(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', sizeof write_buf);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", NULL, 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "../a",
                                               write_buf, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("today", (core_storage_area_t)7, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("unknown", CORE_STORAGE_AREA_STATE, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "too_big",
                                               write_buf, CORE_STORAGE_APP_FILE_MAX + 1u)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/too_big"));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "max",
                                               write_buf, CORE_STORAGE_APP_FILE_MAX) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/max", write_buf,
                                   CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/alias.tmp", "pending", 7));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "alias",
                                               work_buf, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/alias"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/alias.tmp", "pending", 7));
    return 0;
}

static int test_write_total_quota_includes_managed_files(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', CORE_STORAGE_APP_FILE_MAX);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/b", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/c", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/d", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX - 1u));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "ok",
                                               write_buf, 1) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/ok", write_buf, 1));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "too_much",
                                               write_buf, 1) == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/too_much"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/too_much.tmp"));
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', CORE_STORAGE_APP_FILE_MAX);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/data", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/data.bak", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/c1", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/c2", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new",
                                               write_buf, 1) == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new.tmp"));
    return 0;
}

static int test_write_file_count_quota(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    for (size_t i = 0; i < 63; ++i) {
        char path[128];
        const char *area = i < 32 ? "state" : "cache";
        int written = snprintf(path, sizeof path, "/data/apps/today/%s/f%02zu", area,
                               i % 32);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof path);
        TEST_ASSERT(fake_storage_seed(&fake, path, "x", 1));
    }
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new63",
                                               "x", 1) == ESP_OK);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new64",
                                               "x", 1) == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new64"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new64.tmp"));
    TEST_ASSERT(fixture_reset() == 0);
    for (size_t i = 0; i < 64; ++i) {
        char path[128];
        const char *area = i < 32 ? "state" : "cache";
        int written = snprintf(path, sizeof path, "/data/apps/today/%s/f%02zu", area,
                               i % 32);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof path);
        TEST_ASSERT(fake_storage_seed(&fake, path, "x", 1));
    }
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new", "x", 1)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new.tmp"));
    return 0;
}

static int test_write_global_reserve_and_backend_errors(void)
{
    TEST_ASSERT(fixture_configure(CORE_STORAGE_DATA_RESERVE_BYTES + 9) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               "0123456789", 10) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fixture_configure(CORE_STORAGE_DATA_RESERVE_BYTES + 10) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               "0123456789", 10) == ESP_OK);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_DIR_STATS,
                                  "/data/apps/today/state", ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FREE_SPACE, "",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_ENSURE_DIR, "",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_DIR_STATS,
                                  "/data/apps/today/state", ESP_ERR_NOMI_NOT_FOUND, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_OK);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "old", 3));
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "new", 3)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_requires_configure", test_requires_configure},
        {"test_configure_validates_and_preserves_previous",
         test_configure_validates_and_preserves_previous},
        {"test_app_registration_gates_public_api", test_app_registration_gates_public_api},
        {"test_read_copies_and_checks_capacity", test_read_copies_and_checks_capacity},
        {"test_read_missing_zero_length_and_invalid_args",
         test_read_missing_zero_length_and_invalid_args},
        {"test_read_recovers_managed_file", test_read_recovers_managed_file},
        {"test_delete_removes_all_managed_variants", test_delete_removes_all_managed_variants},
        {"test_delete_missing_backup_only_and_backend_error",
         test_delete_missing_backup_only_and_backend_error},
        {"test_write_basic_and_nested_path", test_write_basic_and_nested_path},
        {"test_write_overwrite_and_recovery_before_commit",
         test_write_overwrite_and_recovery_before_commit},
        {"test_write_rejects_invalid_args_and_single_file_limit",
         test_write_rejects_invalid_args_and_single_file_limit},
        {"test_write_total_quota_includes_managed_files",
         test_write_total_quota_includes_managed_files},
        {"test_write_file_count_quota", test_write_file_count_quota},
        {"test_write_global_reserve_and_backend_errors",
         test_write_global_reserve_and_backend_errors},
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
    printf("OK: test_core_storage_app\n");
    return 0;
}
