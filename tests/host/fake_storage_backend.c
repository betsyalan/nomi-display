#include "fake_storage_backend.h"

#include <string.h>

static bool copy_path(char *dst, const char *src)
{
    size_t len = strlen(src);
    if (len >= FAKE_STORAGE_PATH_MAX) {
        return false;
    }
    memcpy(dst, src, len + 1);
    return true;
}

static bool take_fault(fake_storage_backend_t *fake, fake_storage_op_t op,
                       const char *path, esp_err_t *error)
{
    for (size_t i = 0; i < FAKE_STORAGE_MAX_FAULTS; ++i) {
        fake_storage_fault_t *fault = &fake->faults[i];
        if (!fault->used || fault->op != op) {
            continue;
        }
        if (fault->path[0] != '\0' && strcmp(fault->path, path) != 0) {
            continue;
        }
        if (fault->skip > 0) {
            fault->skip -= 1;
            continue;
        }
        *error = fault->error;
        fault->used = false;
        return true;
    }
    return false;
}

fake_storage_file_t *fake_storage_find(fake_storage_backend_t *fake, const char *path)
{
    if (fake == NULL || path == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < FAKE_STORAGE_MAX_FILES; ++i) {
        if (fake->files[i].used && strcmp(fake->files[i].path, path) == 0) {
            return &fake->files[i];
        }
    }
    return NULL;
}

static fake_storage_file_t *alloc_file(fake_storage_backend_t *fake, const char *path)
{
    if (strlen(path) >= FAKE_STORAGE_PATH_MAX) {
        return NULL;
    }
    for (size_t i = 0; i < FAKE_STORAGE_MAX_FILES; ++i) {
        if (!fake->files[i].used) {
            fake->files[i].used = true;
            (void)copy_path(fake->files[i].path, path);
            fake->files[i].size = 0;
            return &fake->files[i];
        }
    }
    return NULL;
}

static esp_err_t fake_file_size(void *ctx, const char *path, size_t *out_size)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || out_size == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_FILE_SIZE, path, &error)) {
        return error;
    }
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    *out_size = file->size;
    return ESP_OK;
}

static esp_err_t fake_read_file(void *ctx, const char *path, uint8_t *buf,
                                size_t len, size_t *out_len)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || buf == NULL || out_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_READ, path, &error)) {
        return error;
    }
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (len != file->size) {
        return ESP_ERR_NOMI_STORAGE_IO;
    }
    if (len > 0) {
        memcpy(buf, file->data, len);
    }
    if (fake->short_read_next) {
        *out_len = len > 0 ? len - 1 : 0;
        fake->short_read_next = false;
    } else {
        *out_len = len;
    }
    return ESP_OK;
}

static esp_err_t fake_write_file(void *ctx, const char *path, const uint8_t *data,
                                 size_t len)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || data == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (strlen(path) >= FAKE_STORAGE_PATH_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (len > FAKE_STORAGE_DATA_MAX) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    esp_err_t injected_error = ESP_OK;
    bool injected = take_fault(fake, FAKE_STORAGE_OP_WRITE, path, &injected_error);
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file == NULL) {
        file = alloc_file(fake, path);
    }
    if (file == NULL) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    file->size = len;
    if (len > 0) {
        memcpy(file->data, data, len);
    }
    if (!injected && fake->corrupt_next_write) {
        if (len > 0) {
            file->data[len - 1] ^= 0xff;
        }
        fake->corrupt_next_write = false;
    }
    if (fake->truncate_next_write) {
        if (file->size > fake->truncate_to) {
            file->size = fake->truncate_to;
        }
        fake->truncate_next_write = false;
    }
    return injected ? injected_error : ESP_OK;
}

static esp_err_t fake_remove_file(void *ctx, const char *path)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_REMOVE, path, &error)) {
        return error;
    }
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file != NULL) {
        file->used = false;
    }
    return ESP_OK;
}

static esp_err_t fake_rename_file(void *ctx, const char *from, const char *to)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || from == NULL || to == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_RENAME, from, &error)) {
        return error;
    }
    fake_storage_file_t *source = fake_storage_find(fake, from);
    if (source == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (strcmp(from, to) == 0) {
        return ESP_OK;
    }
    if (strlen(to) >= FAKE_STORAGE_PATH_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    fake_storage_file_t *destination = fake_storage_find(fake, to);
    if (destination == NULL) {
        destination = alloc_file(fake, to);
    }
    if (destination == NULL) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    destination->size = source->size;
    if (source->size > 0) {
        memcpy(destination->data, source->data, source->size);
    }
    (void)copy_path(destination->path, to);
    source->used = false;
    return ESP_OK;
}

static esp_err_t fake_dir_stats(void *ctx, const char *path, size_t *out_bytes,
                                size_t *out_files)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || path[0] == '\0' || out_bytes == NULL
        || out_files == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_DIR_STATS, path, &error)) {
        return error;
    }
    size_t bytes = 0;
    size_t files = 0;
    size_t prefix_len = strlen(path);
    for (size_t i = 0; i < FAKE_STORAGE_MAX_FILES; ++i) {
        const fake_storage_file_t *file = &fake->files[i];
        if (file->used && strncmp(file->path, path, prefix_len) == 0
            && file->path[prefix_len] == '/') {
            bytes += file->size;
            files += 1;
        }
    }
    if (files == 0) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    *out_bytes = bytes;
    *out_files = files;
    return ESP_OK;
}

static esp_err_t fake_ensure_dir(void *ctx, const char *path)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || path[0] == '\0') {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_ENSURE_DIR, path, &error)) {
        return error;
    }
    if (!copy_path(fake->last_ensured_path, path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    fake->had_ensure_dir = true;
    return ESP_OK;
}

static esp_err_t fake_free_space(void *ctx, const char *path, size_t *out_free_bytes)
{
    fake_storage_backend_t *fake = ctx;
    if (fake == NULL || path == NULL || path[0] == '\0' || out_free_bytes == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = ESP_OK;
    if (take_fault(fake, FAKE_STORAGE_OP_FREE_SPACE, path, &error)) {
        return error;
    }
    *out_free_bytes = fake->free_space_bytes;
    return ESP_OK;
}

void fake_storage_init(fake_storage_backend_t *fake)
{
    memset(fake, 0, sizeof(*fake));
    fake->backend.ctx = fake;
    fake->backend.file_size = fake_file_size;
    fake->backend.read_file = fake_read_file;
    fake->backend.write_file = fake_write_file;
    fake->backend.remove_file = fake_remove_file;
    fake->backend.rename_file = fake_rename_file;
    fake->backend.dir_stats = fake_dir_stats;
    fake->backend.ensure_dir = fake_ensure_dir;
    fake->backend.free_space = fake_free_space;
    fake->free_space_bytes = 3u * 1024u * 1024u;
}

bool fake_storage_seed(fake_storage_backend_t *fake, const char *path,
                       const void *data, size_t len)
{
    if (fake == NULL || path == NULL || (data == NULL && len > 0)
        || len > FAKE_STORAGE_DATA_MAX || strlen(path) >= FAKE_STORAGE_PATH_MAX) {
        return false;
    }
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file == NULL) {
        file = alloc_file(fake, path);
    }
    if (file == NULL) {
        return false;
    }
    file->size = len;
    if (len > 0) {
        memcpy(file->data, data, len);
    }
    return true;
}

bool fake_storage_equal(fake_storage_backend_t *fake, const char *path,
                        const void *data, size_t len)
{
    if (data == NULL && len > 0) {
        return false;
    }
    fake_storage_file_t *file = fake_storage_find(fake, path);
    if (file == NULL || file->size != len) {
        return false;
    }
    return len == 0 || memcmp(file->data, data, len) == 0;
}

bool fake_storage_absent(fake_storage_backend_t *fake, const char *path)
{
    return fake_storage_find(fake, path) == NULL;
}

bool fake_storage_fail(fake_storage_backend_t *fake, fake_storage_op_t op,
                       const char *path, esp_err_t error, int skip)
{
    if (fake == NULL || path == NULL || strlen(path) >= FAKE_STORAGE_PATH_MAX) {
        return false;
    }
    for (size_t i = 0; i < FAKE_STORAGE_MAX_FAULTS; ++i) {
        fake_storage_fault_t *fault = &fake->faults[i];
        if (!fault->used) {
            fault->used = true;
            fault->op = op;
            fault->error = error;
            fault->skip = skip;
            (void)copy_path(fault->path, path);
            return true;
        }
    }
    return false;
}

void fake_storage_corrupt_next_write(fake_storage_backend_t *fake)
{
    if (fake != NULL) {
        fake->corrupt_next_write = true;
    }
}

void fake_storage_truncate_next_write(fake_storage_backend_t *fake, size_t len)
{
    if (fake != NULL) {
        fake->truncate_next_write = true;
        fake->truncate_to = len;
    }
}

void fake_storage_short_read_next(fake_storage_backend_t *fake)
{
    if (fake != NULL) {
        fake->short_read_next = true;
    }
}

void fake_storage_set_free_space(fake_storage_backend_t *fake, size_t free_bytes)
{
    if (fake != NULL) {
        fake->free_space_bytes = free_bytes;
    }
}
