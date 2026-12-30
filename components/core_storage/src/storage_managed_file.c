#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nomi/storage_internal.h"

static bool append_suffix(const char *path, const char *suffix, char *out,
                          size_t out_size)
{
    size_t path_len = strlen(path);
    size_t suffix_len = strlen(suffix);
    if (path_len + suffix_len + 1 > out_size) {
        return false;
    }
    memcpy(out, path, path_len);
    memcpy(out + path_len, suffix, suffix_len);
    out[path_len + suffix_len] = '\0';
    return true;
}

static bool backend_valid(const core_storage_backend_t *backend)
{
    return backend != NULL && backend->file_size != NULL
           && backend->read_file != NULL && backend->write_file != NULL
           && backend->remove_file != NULL && backend->rename_file != NULL;
}

static bool file_valid(const core_storage_file_t *file)
{
    if (file == NULL || !backend_valid(file->backend) || file->path == NULL
        || file->path[0] == '\0' || file->max_size == 0
        || file->validate == NULL) {
        return false;
    }
    char probe[CORE_STORAGE_MANAGED_PATH_MAX];
    return append_suffix(file->path, ".corrupt", probe, sizeof probe);
}

static void discard_tmp(const core_storage_file_t *file, const char *tmp_path)
{
    (void)file->backend->remove_file(file->backend->ctx, tmp_path);
}

esp_err_t core_storage_managed_write(const core_storage_file_t *file,
                                     const void *data, size_t len,
                                     void *verify_buf, size_t verify_capacity)
{
    if (!file_valid(file) || data == NULL || verify_buf == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (verify_capacity < file->max_size) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (len > file->max_size) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (file->validate(data, len, file->validate_ctx) != ESP_OK) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    char tmp_path[CORE_STORAGE_MANAGED_PATH_MAX];
    char bak_path[CORE_STORAGE_MANAGED_PATH_MAX];
    if (!append_suffix(file->path, ".tmp", tmp_path, sizeof tmp_path)
        || !append_suffix(file->path, ".bak", bak_path, sizeof bak_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    const core_storage_backend_t *backend = file->backend;
    esp_err_t error = backend->write_file(backend->ctx, tmp_path, data, len);
    if (error != ESP_OK) {
        discard_tmp(file, tmp_path);
        return error;
    }

    size_t size = 0;
    if (backend->file_size(backend->ctx, tmp_path, &size) != ESP_OK || size != len) {
        discard_tmp(file, tmp_path);
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    size_t read_len = 0;
    if (backend->read_file(backend->ctx, tmp_path, verify_buf, len, &read_len)
            != ESP_OK
        || read_len != len) {
        discard_tmp(file, tmp_path);
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    if ((len > 0 && memcmp(verify_buf, data, len) != 0)
        || file->validate(verify_buf, len, file->validate_ctx) != ESP_OK) {
        discard_tmp(file, tmp_path);
        return ESP_ERR_NOMI_STORAGE_IO;
    }

    error = backend->remove_file(backend->ctx, bak_path);
    if (error != ESP_OK) {
        discard_tmp(file, tmp_path);
        return error;
    }
    error = backend->file_size(backend->ctx, file->path, &size);
    if (error == ESP_OK) {
        error = backend->rename_file(backend->ctx, file->path, bak_path);
        if (error != ESP_OK) {
            discard_tmp(file, tmp_path);
            return error;
        }
    } else if (error != ESP_ERR_NOMI_NOT_FOUND) {
        discard_tmp(file, tmp_path);
        return error;
    }
    error = backend->rename_file(backend->ctx, tmp_path, file->path);
    if (error != ESP_OK) {
        size_t backup_size = 0;
        if (backend->file_size(backend->ctx, bak_path, &backup_size) == ESP_OK) {
            (void)backend->rename_file(backend->ctx, bak_path, file->path);
        }
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    return ESP_OK;
}
