#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_vfs_fat.h"
#include "nomi/storage_target.h"

#define NOMI_TARGET_PATH_MAX 512

static const char *TAG = "nomi.storage";
static wl_handle_t s_data_wl_handle = WL_INVALID_HANDLE;
static bool s_data_mounted;

static esp_err_t map_errno(int error_no)
{
    if (error_no == ENOENT || error_no == ENOTDIR) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (error_no == ENOSPC) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    return ESP_ERR_NOMI_STORAGE_IO;
}

static bool data_path_valid(const char *path)
{
    return path != NULL
           && (strcmp(path, "/data") == 0 || strncmp(path, "/data/", 6) == 0);
}

static esp_err_t ensure_dir_internal(const char *path)
{
    if (!data_path_valid(path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char buffer[NOMI_TARGET_PATH_MAX];
    size_t length = strlen(path);
    if (length == 0 || length >= sizeof buffer) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memcpy(buffer, path, length + 1);
    while (length > 1 && buffer[length - 1] == '/') {
        buffer[--length] = '\0';
    }
    for (size_t i = 1; i < length; ++i) {
        if (buffer[i] != '/') {
            continue;
        }
        buffer[i] = '\0';
        if (mkdir(buffer, 0777) != 0 && errno != EEXIST) {
            return map_errno(errno);
        }
        buffer[i] = '/';
    }
    if (mkdir(buffer, 0777) != 0 && errno != EEXIST) {
        return map_errno(errno);
    }
    struct stat info;
    if (stat(buffer, &info) != 0 || !S_ISDIR(info.st_mode)) {
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    return ESP_OK;
}

static esp_err_t partition_prefix_blank(const esp_partition_t *partition,
                                        bool *out_blank)
{
    uint8_t buffer[256];
    size_t limit = partition->size < 4096u ? partition->size : 4096u;
    for (size_t offset = 0; offset < limit; offset += sizeof buffer) {
        size_t chunk = limit - offset;
        if (chunk > sizeof buffer) {
            chunk = sizeof buffer;
        }
        esp_err_t error = esp_partition_read(partition, offset, buffer, chunk);
        if (error != ESP_OK) {
            return ESP_ERR_NOMI_STORAGE_IO;
        }
        for (size_t i = 0; i < chunk; ++i) {
            if (buffer[i] != 0xFF) {
                *out_blank = false;
                return ESP_OK;
            }
        }
    }
    *out_blank = true;
    return ESP_OK;
}

esp_err_t core_storage_target_data_mount(void)
{
    if (s_data_mounted) {
        return ESP_OK;
    }
    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "data");
    if (partition == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    bool blank = false;
    esp_err_t error = partition_prefix_blank(partition, &blank);
    if (error != ESP_OK) {
        return error;
    }
    esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = blank,
        .max_files = 8,
        .allocation_unit_size = 0,
    };
    wl_handle_t handle = WL_INVALID_HANDLE;
    error = esp_vfs_fat_spiflash_mount_rw_wl("/data", "data", &mount_config,
                                             &handle);
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "data mount failed (%s), format_if_mount_failed=%d",
                 esp_err_to_name(error), (int)blank);
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    s_data_wl_handle = handle;
    s_data_mounted = true;
    static const char *const directories[] = {
        "/data/apps",
        "/data/weather",
        "/data/system",
    };
    for (size_t i = 0; i < sizeof directories / sizeof directories[0]; ++i) {
        error = ensure_dir_internal(directories[i]);
        if (error != ESP_OK) {
            ESP_LOGE(TAG, "cannot create %s: %s", directories[i],
                     esp_err_to_name(error));
            return error;
        }
    }
    return ESP_OK;
}

static esp_err_t target_file_size(void *ctx, const char *path, size_t *out_size)
{
    (void)ctx;
    if (!data_path_valid(path) || out_size == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    struct stat info;
    if (stat(path, &info) != 0) {
        return map_errno(errno);
    }
    if (!S_ISREG(info.st_mode)) {
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    *out_size = (size_t)info.st_size;
    return ESP_OK;
}

static esp_err_t target_read_file(void *ctx, const char *path, uint8_t *buf,
                                  size_t len, size_t *out_len)
{
    (void)ctx;
    if (!data_path_valid(path) || buf == NULL || out_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    *out_len = 0;
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return map_errno(errno);
    }
    size_t total = 0;
    bool failed = false;
    int error_no = 0;
    while (total < len) {
        size_t got = fread(buf + total, 1, len - total, file);
        total += got;
        if (got == 0) {
            if (ferror(file)) {
                failed = true;
                error_no = errno;
            }
            break;
        }
    }
    if (!failed && total != len) {
        failed = true;
        error_no = EIO;
    }
    if (fclose(file) != 0 && !failed) {
        failed = true;
        error_no = errno;
    }
    if (failed) {
        return map_errno(error_no);
    }
    *out_len = total;
    return ESP_OK;
}

static esp_err_t target_write_file(void *ctx, const char *path, const uint8_t *data,
                                   size_t len)
{
    (void)ctx;
    if (!data_path_valid(path) || (len > 0 && data == NULL)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return map_errno(errno);
    }
    bool failed = false;
    int error_no = 0;
    size_t total = 0;
    while (total < len) {
        size_t written = fwrite(data + total, 1, len - total, file);
        if (written == 0) {
            failed = true;
            error_no = errno;
            break;
        }
        total += written;
    }
    if (!failed && fflush(file) != 0) {
        failed = true;
        error_no = errno;
    }
    if (!failed) {
        if (fsync(fileno(file)) != 0 && errno != ENOSYS && errno != EINVAL) {
            failed = true;
            error_no = errno;
        }
    }
    if (fclose(file) != 0 && !failed) {
        failed = true;
        error_no = errno;
    }
    return failed ? map_errno(error_no) : ESP_OK;
}

static esp_err_t target_remove_file(void *ctx, const char *path)
{
    (void)ctx;
    if (!data_path_valid(path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (remove(path) == 0) {
        return ESP_OK;
    }
    if (errno == ENOENT) {
        return ESP_OK;
    }
    return map_errno(errno);
}

static esp_err_t target_rename_file(void *ctx, const char *from, const char *to)
{
    (void)ctx;
    if (!data_path_valid(from) || !data_path_valid(to)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    struct stat info;
    if (stat(from, &info) != 0) {
        return map_errno(errno);
    }
    if (remove(to) != 0 && errno != ENOENT) {
        return map_errno(errno);
    }
    if (rename(from, to) != 0) {
        return map_errno(errno);
    }
    return ESP_OK;
}

static esp_err_t dir_stats_recursive(const char *path, size_t *out_bytes,
                                     size_t *out_files)
{
    DIR *directory = opendir(path);
    if (directory == NULL) {
        return map_errno(errno);
    }
    esp_err_t result = ESP_OK;
    struct dirent *entry;
    for (;;) {
        /* readdir returns NULL for both end-of-directory and I/O errors. */
        errno = 0;
        entry = readdir(directory);
        if (entry == NULL) {
            if (errno != 0) {
                result = map_errno(errno);
            }
            break;
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        char child[NOMI_TARGET_PATH_MAX];
        int written = snprintf(child, sizeof child, "%s/%s", path, entry->d_name);
        if (written < 0 || (size_t)written >= sizeof child) {
            result = ESP_ERR_NOMI_STORAGE_IO;
            break;
        }
        struct stat info;
        if (stat(child, &info) != 0) {
            result = map_errno(errno);
            break;
        }
        if (S_ISDIR(info.st_mode)) {
            result = dir_stats_recursive(child, out_bytes, out_files);
            if (result != ESP_OK) {
                break;
            }
        } else if (S_ISREG(info.st_mode)) {
            *out_bytes += (size_t)info.st_size;
            *out_files += 1;
        }
    }
    if (closedir(directory) != 0 && result == ESP_OK) {
        result = map_errno(errno);
    }
    return result;
}

static esp_err_t target_dir_stats(void *ctx, const char *path, size_t *out_bytes,
                                  size_t *out_files)
{
    (void)ctx;
    if (!data_path_valid(path) || out_bytes == NULL || out_files == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t bytes = 0;
    size_t files = 0;
    esp_err_t error = dir_stats_recursive(path, &bytes, &files);
    if (error == ESP_OK) {
        *out_bytes = bytes;
        *out_files = files;
    }
    return error;
}

static esp_err_t target_ensure_dir(void *ctx, const char *path)
{
    (void)ctx;
    return ensure_dir_internal(path);
}

static esp_err_t target_free_space(void *ctx, const char *path,
                                   size_t *out_free_bytes)
{
    (void)ctx;
    if (!data_path_valid(path) || out_free_bytes == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    uint64_t total_bytes = 0;
    uint64_t free_bytes = 0;
    esp_err_t error = esp_vfs_fat_info("/data", &total_bytes, &free_bytes);
    if (error != ESP_OK) {
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    *out_free_bytes = free_bytes > SIZE_MAX ? SIZE_MAX : (size_t)free_bytes;
    return ESP_OK;
}

static const core_storage_backend_t g_file_backend = {
    .ctx = NULL,
    .file_size = target_file_size,
    .read_file = target_read_file,
    .write_file = target_write_file,
    .remove_file = target_remove_file,
    .rename_file = target_rename_file,
    .dir_stats = target_dir_stats,
    .ensure_dir = target_ensure_dir,
    .free_space = target_free_space,
};

const core_storage_backend_t *core_storage_target_file_backend(void)
{
    return &g_file_backend;
}
