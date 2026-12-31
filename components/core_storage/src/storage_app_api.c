#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/storage_internal.h"

static core_storage_config_t g_storage;
static bool g_configured;

const core_storage_backend_t *core_storage_active_backend(void)
{
    return g_configured ? g_storage.backend : NULL;
}

static bool backend_valid(const core_storage_backend_t *backend)
{
    return backend != NULL && backend->file_size != NULL
           && backend->read_file != NULL && backend->write_file != NULL
           && backend->remove_file != NULL && backend->rename_file != NULL
           && backend->dir_stats != NULL && backend->ensure_dir != NULL
           && backend->free_space != NULL;
}

static bool config_valid(const core_storage_config_t *config)
{
    return config != NULL && backend_valid(config->backend)
           && config->work_buf != NULL
           && config->work_buf_size >= CORE_STORAGE_APP_FILE_MAX
           && config->app_registered != NULL;
}

static bool target_valid(const char *app_id, core_storage_area_t area,
                         const char *rel_path)
{
    return core_storage_app_id_valid(app_id)
           && core_storage_rel_path_valid(rel_path)
           && (area == CORE_STORAGE_AREA_STATE || area == CORE_STORAGE_AREA_CACHE);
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

static esp_err_t accept_any(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)len;
    (void)ctx;
    return ESP_OK;
}

static esp_err_t area_usage(const char *path, size_t *out_bytes, size_t *out_files)
{
    size_t bytes = 0;
    size_t files = 0;
    esp_err_t error = g_storage.backend->dir_stats(g_storage.backend->ctx, path,
                                                   &bytes, &files);
    if (error == ESP_ERR_NOMI_NOT_FOUND) {
        *out_bytes = 0;
        *out_files = 0;
        return ESP_OK;
    }
    if (error != ESP_OK) {
        return error;
    }
    *out_bytes = bytes;
    *out_files = files;
    return ESP_OK;
}

static bool parent_path(const char *path, char *out, size_t out_size)
{
    const char *slash = strrchr(path, '/');
    if (slash == NULL || slash == path) {
        return false;
    }
    size_t len = (size_t)(slash - path);
    if (len + 1 > out_size) {
        return false;
    }
    memcpy(out, path, len);
    out[len] = '\0';
    return true;
}

esp_err_t core_storage_configure(const core_storage_config_t *config)
{
    if (!config_valid(config)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    g_storage = *config;
    g_configured = true;
    return ESP_OK;
}

esp_err_t core_storage_read_file(const char *app_id, core_storage_area_t area,
                                 const char *rel_path, void *buf, size_t *inout_len)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (buf == NULL || inout_len == NULL || !target_valid(app_id, area, rel_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (buffers_overlap(buf, *inout_len, g_storage.work_buf,
                        g_storage.work_buf_size)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!g_storage.app_registered(app_id, g_storage.app_registered_ctx)) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }

    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    esp_err_t error = core_storage_build_app_path(app_id, area, rel_path, path,
                                                  sizeof path);
    if (error != ESP_OK) {
        return error;
    }
    core_storage_file_t file = {0};
    file.backend = g_storage.backend;
    file.path = path;
    file.max_size = CORE_STORAGE_APP_FILE_MAX;
    file.validate = accept_any;
    size_t loaded_len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    error = core_storage_managed_load(&file, g_storage.work_buf,
                                      g_storage.work_buf_size, &loaded_len, &source);
    if (error != ESP_OK) {
        return error;
    }
    (void)source;
    size_t capacity = *inout_len;
    if (capacity < loaded_len) {
        *inout_len = loaded_len;
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (loaded_len > 0) {
        memcpy(buf, g_storage.work_buf, loaded_len);
    }
    *inout_len = loaded_len;
    return ESP_OK;
}

esp_err_t core_storage_delete_file(const char *app_id, core_storage_area_t area,
                                   const char *rel_path)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (!target_valid(app_id, area, rel_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!g_storage.app_registered(app_id, g_storage.app_registered_ctx)) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }

    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    esp_err_t error = core_storage_build_app_path(app_id, area, rel_path, path,
                                                  sizeof path);
    if (error != ESP_OK) {
        return error;
    }
    const char *suffixes[] = {"", ".tmp", ".bak", ".corrupt"};
    bool removed = false;
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        char variant[CORE_STORAGE_MANAGED_PATH_MAX];
        int written = snprintf(variant, sizeof variant, "%s%s", path, suffixes[i]);
        if (written < 0 || (size_t)written >= sizeof variant) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        size_t size = 0;
        error = g_storage.backend->file_size(g_storage.backend->ctx, variant, &size);
        if (error == ESP_ERR_NOMI_NOT_FOUND) {
            continue;
        }
        if (error != ESP_OK) {
            return error;
        }
        error = g_storage.backend->remove_file(g_storage.backend->ctx, variant);
        if (error != ESP_OK) {
            return error;
        }
        removed = true;
    }
    return removed ? ESP_OK : ESP_ERR_NOMI_NOT_FOUND;
}

esp_err_t core_storage_app_config_load(const char *app_id,
                                       core_storage_validate_fn_t validate,
                                       void *validate_ctx, void *out_buf,
                                       size_t out_capacity, size_t *out_len,
                                       core_storage_recovery_source_t *out_source)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (!core_storage_app_id_valid(app_id) || validate == NULL || out_buf == NULL
        || out_len == NULL || out_source == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    esp_err_t error = core_storage_build_app_config_path(app_id, path, sizeof path);
    if (error != ESP_OK) {
        return error;
    }
    core_storage_file_t file = {0};
    file.backend = g_storage.backend;
    file.path = path;
    file.max_size = CORE_STORAGE_APP_CONFIG_FILE_MAX;
    file.validate = validate;
    file.validate_ctx = validate_ctx;
    return core_storage_managed_load(&file, out_buf, out_capacity, out_len,
                                     out_source);
}

esp_err_t core_storage_app_config_write(const char *app_id, const void *data,
                                        size_t len,
                                        core_storage_validate_fn_t validate,
                                        void *validate_ctx)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (!core_storage_app_id_valid(app_id) || data == NULL || validate == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (buffers_overlap(data, len, g_storage.work_buf, g_storage.work_buf_size)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (len > CORE_STORAGE_APP_CONFIG_FILE_MAX) {
        return ESP_ERR_NOMI_QUOTA;
    }
    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    esp_err_t error = core_storage_build_app_config_path(app_id, path, sizeof path);
    if (error != ESP_OK) {
        return error;
    }
    core_storage_file_t file = {0};
    file.backend = g_storage.backend;
    file.path = path;
    file.max_size = CORE_STORAGE_APP_CONFIG_FILE_MAX;
    file.validate = validate;
    file.validate_ctx = validate_ctx;
    size_t recovered_len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    error = core_storage_managed_load(&file, g_storage.work_buf,
                                      g_storage.work_buf_size, &recovered_len, &source);
    if (error != ESP_OK && error != ESP_ERR_NOMI_NOT_FOUND) {
        return error;
    }
    size_t free_bytes = 0;
    error = g_storage.backend->free_space(g_storage.backend->ctx, "/data",
                                          &free_bytes);
    if (error != ESP_OK) {
        return error;
    }
    if (free_bytes < len + CORE_STORAGE_DATA_RESERVE_BYTES) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    char parent[CORE_STORAGE_MANAGED_PATH_MAX];
    if (!parent_path(path, parent, sizeof parent)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    error = g_storage.backend->ensure_dir(g_storage.backend->ctx, parent);
    if (error != ESP_OK) {
        return error;
    }
    return core_storage_managed_write(&file, data, len, g_storage.work_buf,
                                      g_storage.work_buf_size);
}

esp_err_t core_storage_write_file_atomic(const char *app_id, core_storage_area_t area,
                                         const char *rel_path, const void *data, size_t len)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (data == NULL || !target_valid(app_id, area, rel_path)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (buffers_overlap(data, len, g_storage.work_buf, g_storage.work_buf_size)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (len > CORE_STORAGE_APP_FILE_MAX) {
        return ESP_ERR_NOMI_QUOTA;
    }
    if (!g_storage.app_registered(app_id, g_storage.app_registered_ctx)) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }

    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    char state_path[CORE_STORAGE_MANAGED_PATH_MAX];
    char cache_path[CORE_STORAGE_MANAGED_PATH_MAX];
    esp_err_t error = core_storage_build_app_path(app_id, area, rel_path, path,
                                                  sizeof path);
    if (error != ESP_OK) {
        return error;
    }
    error = core_storage_build_area_path(app_id, CORE_STORAGE_AREA_STATE, state_path,
                                         sizeof state_path);
    if (error != ESP_OK) {
        return error;
    }
    error = core_storage_build_area_path(app_id, CORE_STORAGE_AREA_CACHE, cache_path,
                                         sizeof cache_path);
    if (error != ESP_OK) {
        return error;
    }

    core_storage_file_t file = {0};
    file.backend = g_storage.backend;
    file.path = path;
    file.max_size = CORE_STORAGE_APP_FILE_MAX;
    file.validate = accept_any;
    size_t recovered_len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    error = core_storage_managed_load(&file, g_storage.work_buf,
                                      g_storage.work_buf_size, &recovered_len, &source);
    if (error != ESP_OK && error != ESP_ERR_NOMI_NOT_FOUND) {
        return error;
    }
    (void)recovered_len;
    (void)source;

    size_t state_bytes = 0;
    size_t state_files = 0;
    size_t cache_bytes = 0;
    size_t cache_files = 0;
    error = area_usage(state_path, &state_bytes, &state_files);
    if (error != ESP_OK) {
        return error;
    }
    error = area_usage(cache_path, &cache_bytes, &cache_files);
    if (error != ESP_OK) {
        return error;
    }
    if (state_files > CORE_STORAGE_APP_QUOTA_FILES
        || cache_files > CORE_STORAGE_APP_QUOTA_FILES - state_files
        || state_files + cache_files + 1 > CORE_STORAGE_APP_QUOTA_FILES) {
        return ESP_ERR_NOMI_QUOTA;
    }
    if (state_bytes > CORE_STORAGE_APP_QUOTA_BYTES
        || cache_bytes > CORE_STORAGE_APP_QUOTA_BYTES - state_bytes
        || state_bytes + cache_bytes
               > CORE_STORAGE_APP_QUOTA_BYTES - len) {
        return ESP_ERR_NOMI_QUOTA;
    }

    size_t free_bytes = 0;
    error = g_storage.backend->free_space(g_storage.backend->ctx, "/data",
                                          &free_bytes);
    if (error != ESP_OK) {
        return error;
    }
    if (free_bytes < len + CORE_STORAGE_DATA_RESERVE_BYTES) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }

    char parent[CORE_STORAGE_MANAGED_PATH_MAX];
    if (!parent_path(path, parent, sizeof parent)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    error = g_storage.backend->ensure_dir(g_storage.backend->ctx, parent);
    if (error != ESP_OK) {
        return error;
    }
    return core_storage_managed_write(&file, data, len, g_storage.work_buf,
                                      g_storage.work_buf_size);
}
