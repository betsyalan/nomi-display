#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test_support.h"

struct dirent *nomi_test_readdir(DIR *dirp);
#define readdir nomi_test_readdir
#include "../../components/core_storage/target/storage_target.c"
#undef readdir

static int g_readdir_step;
static int g_readdir_error;
static struct dirent g_readdir_entry;

struct dirent *nomi_test_readdir(DIR *dirp)
{
    (void)dirp;
    if (g_readdir_step == 0) {
        g_readdir_step += 1;
        memset(&g_readdir_entry, 0, sizeof g_readdir_entry);
        strcpy(g_readdir_entry.d_name, "file.bin");
        return &g_readdir_entry;
    }
    if (g_readdir_step == 1) {
        g_readdir_step += 1;
        if (g_readdir_error != 0) {
            errno = g_readdir_error;
        }
        return NULL;
    }
    return NULL;
}

const char *esp_err_to_name(esp_err_t err)
{
    (void)err;
    return "test";
}

const esp_partition_t *esp_partition_find_first(esp_partition_type_t type,
                                                esp_partition_subtype_t subtype,
                                                const char *label)
{
    (void)type;
    (void)subtype;
    (void)label;
    return NULL;
}

esp_err_t esp_partition_read(const esp_partition_t *partition, size_t src_offset,
                             void *dst, size_t size)
{
    (void)partition;
    (void)src_offset;
    (void)dst;
    (void)size;
    return ESP_FAIL;
}

esp_err_t esp_vfs_fat_spiflash_mount_rw_wl(
    const char *base_path, const char *partition_label,
    const esp_vfs_fat_mount_config_t *mount_config, wl_handle_t *wl_handle)
{
    (void)base_path;
    (void)partition_label;
    (void)mount_config;
    (void)wl_handle;
    return ESP_FAIL;
}

esp_err_t esp_vfs_fat_info(const char *base_path, uint64_t *out_total_bytes,
                           uint64_t *out_free_bytes)
{
    (void)base_path;
    (void)out_total_bytes;
    (void)out_free_bytes;
    return ESP_FAIL;
}

static int make_fixture(char *dir, size_t dir_size, char *path, size_t path_size)
{
    const char *root = getenv("TMPDIR");
    if (root == NULL || root[0] == '\0') {
        root = "/tmp";
    }
    int written = snprintf(dir, dir_size, "%s/nomi-target-dir-stats-XXXXXX", root);
    if (written < 0 || (size_t)written >= dir_size) {
        return 1;
    }
    if (mkdtemp(dir) == NULL) {
        return 1;
    }
    written = snprintf(path, path_size, "%s/file.bin", dir);
    if (written < 0 || (size_t)written >= path_size) {
        rmdir(dir);
        return 1;
    }
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        rmdir(dir);
        return 1;
    }
    if (fwrite("abcd", 1, 4, file) != 4 || fclose(file) != 0) {
        remove(path);
        rmdir(dir);
        return 1;
    }
    return 0;
}

static void reset_readdir(int error_number)
{
    g_readdir_step = 0;
    g_readdir_error = error_number;
}

static int test_readdir_error_is_propagated(void)
{
    char dir[512];
    char path[512];
    TEST_ASSERT(make_fixture(dir, sizeof dir, path, sizeof path) == 0);
    reset_readdir(EIO);
    size_t bytes = 0;
    size_t files = 0;
    esp_err_t error = dir_stats_recursive(dir, &bytes, &files);
    remove(path);
    rmdir(dir);
    TEST_ASSERT(error == ESP_ERR_NOMI_STORAGE_IO);
    return 0;
}

static int test_readdir_full_is_mapped_to_storage_full(void)
{
    char dir[512];
    char path[512];
    TEST_ASSERT(make_fixture(dir, sizeof dir, path, sizeof path) == 0);
    reset_readdir(ENOSPC);
    size_t bytes = 0;
    size_t files = 0;
    esp_err_t error = dir_stats_recursive(dir, &bytes, &files);
    remove(path);
    rmdir(dir);
    TEST_ASSERT(error == ESP_ERR_NOMI_STORAGE_FULL);
    return 0;
}

static int test_end_of_directory_is_success(void)
{
    char dir[512];
    char path[512];
    TEST_ASSERT(make_fixture(dir, sizeof dir, path, sizeof path) == 0);
    reset_readdir(0);
    size_t bytes = 0;
    size_t files = 0;
    esp_err_t error = dir_stats_recursive(dir, &bytes, &files);
    remove(path);
    rmdir(dir);
    TEST_ASSERT(error == ESP_OK);
    TEST_ASSERT(bytes == 4);
    TEST_ASSERT(files == 1);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_readdir_error_is_propagated", test_readdir_error_is_propagated},
        {"test_readdir_full_is_mapped_to_storage_full",
         test_readdir_full_is_mapped_to_storage_full},
        {"test_end_of_directory_is_success", test_end_of_directory_is_success},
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
    printf("OK: test_core_storage_target_dir_stats\n");
    return 0;
}
