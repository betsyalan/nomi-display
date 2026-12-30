#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nomi/storage_internal.h"

#define CORE_STORAGE_INTERNAL_CONTENT_INVALID ((esp_err_t)0x7FFF0001)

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

static bool buffers_overlap(const void *a, size_t a_len, const void *b,
                            size_t b_len)
{
    if (a_len == 0 || b_len == 0) {
        return false;
    }
    uintptr_t a_start = (uintptr_t)a;
    uintptr_t b_start = (uintptr_t)b;
    if (a_start <= b_start) {
        return b_start - a_start < a_len;
    }
    return a_start - b_start < b_len;
}

static void remove_best_effort(const core_storage_file_t *file, const char *path)
{
    (void)file->backend->remove_file(file->backend->ctx, path);
}

static void discard_tmp(const core_storage_file_t *file, const char *tmp_path)
{
    remove_best_effort(file, tmp_path);
}

static esp_err_t read_validated(const core_storage_file_t *file, const char *path,
                                uint8_t *buf, size_t *out_size)
{
    size_t size = 0;
    esp_err_t error = file->backend->file_size(file->backend->ctx, path, &size);
    if (error != ESP_OK) {
        return error;
    }
    if (size > file->max_size) {
        return CORE_STORAGE_INTERNAL_CONTENT_INVALID;
    }
    size_t read_len = 0;
    error = file->backend->read_file(file->backend->ctx, path, buf, size, &read_len);
    if (error != ESP_OK) {
        return error;
    }
    if (read_len != size) {
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    if (file->validate(buf, size, file->validate_ctx) != ESP_OK) {
        return CORE_STORAGE_INTERNAL_CONTENT_INVALID;
    }
    *out_size = size;
    return ESP_OK;
}

esp_err_t core_storage_managed_load(const core_storage_file_t *file,
                                    void *out_buf, size_t out_capacity,
                                    size_t *out_len,
                                    core_storage_recovery_source_t *out_source)
{
    if (!file_valid(file) || out_buf == NULL || out_len == NULL
        || out_source == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    *out_len = 0;
    *out_source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    if (out_capacity < file->max_size) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }

    char tmp_path[CORE_STORAGE_MANAGED_PATH_MAX];
    char bak_path[CORE_STORAGE_MANAGED_PATH_MAX];
    char corrupt_path[CORE_STORAGE_MANAGED_PATH_MAX];
    if (!append_suffix(file->path, ".tmp", tmp_path, sizeof tmp_path)
        || !append_suffix(file->path, ".bak", bak_path, sizeof bak_path)
        || !append_suffix(file->path, ".corrupt", corrupt_path, sizeof corrupt_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    uint8_t *buf = out_buf;
    size_t main_size = 0;
    esp_err_t error = read_validated(file, file->path, buf, &main_size);
    if (error == ESP_OK) {
        *out_len = main_size;
        *out_source = CORE_STORAGE_RECOVERY_SOURCE_MAIN;
        remove_best_effort(file, tmp_path);
        return ESP_OK;
    }
    if (error != ESP_ERR_NOMI_NOT_FOUND
        && error != CORE_STORAGE_INTERNAL_CONTENT_INVALID) {
        return error;
    }
    if (error == CORE_STORAGE_INTERNAL_CONTENT_INVALID) {
        remove_best_effort(file, corrupt_path);
        (void)file->backend->rename_file(file->backend->ctx, file->path,
                                         corrupt_path);
    }

    const char *candidate_paths[2] = {tmp_path, bak_path};
    const core_storage_recovery_source_t candidate_sources[2] = {
        CORE_STORAGE_RECOVERY_SOURCE_TMP,
        CORE_STORAGE_RECOVERY_SOURCE_BAK,
    };
    esp_err_t remembered_error = ESP_OK;
    for (size_t i = 0; i < 2; ++i) {
        size_t candidate_size = 0;
        error = read_validated(file, candidate_paths[i], buf, &candidate_size);
        if (error == ESP_OK) {
            error = file->backend->write_file(file->backend->ctx, file->path, buf,
                                              candidate_size);
            if (error != ESP_OK) {
                return error;
            }
            remove_best_effort(file, tmp_path);
            *out_len = candidate_size;
            *out_source = candidate_sources[i];
            return ESP_OK;
        }
        if (error == ESP_ERR_NOMI_NOT_FOUND
            || error == CORE_STORAGE_INTERNAL_CONTENT_INVALID) {
            continue;
        }
        if (remembered_error == ESP_OK) {
            remembered_error = error;
        }
    }
    return remembered_error == ESP_OK ? ESP_ERR_NOMI_NOT_FOUND : remembered_error;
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
    if (len > file->max_size
        || buffers_overlap(data, len, verify_buf, verify_capacity)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (file->validate(data, len, file->validate_ctx) != ESP_OK) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    size_t recovered_len = 0;
    core_storage_recovery_source_t recovered_source =
        CORE_STORAGE_RECOVERY_SOURCE_NONE;
    esp_err_t error = core_storage_managed_load(
        file, verify_buf, verify_capacity, &recovered_len, &recovered_source);
    if (error != ESP_OK && error != ESP_ERR_NOMI_NOT_FOUND) {
        return error;
    }
    (void)recovered_len;
    (void)recovered_source;

    char tmp_path[CORE_STORAGE_MANAGED_PATH_MAX];
    char bak_path[CORE_STORAGE_MANAGED_PATH_MAX];
    if (!append_suffix(file->path, ".tmp", tmp_path, sizeof tmp_path)
        || !append_suffix(file->path, ".bak", bak_path, sizeof bak_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }

    const core_storage_backend_t *backend = file->backend;
    error = backend->write_file(backend->ctx, tmp_path, data, len);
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
