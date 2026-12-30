#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/storage_internal.h"

static core_storage_config_t g_storage;
static bool g_configured;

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

static esp_err_t accept_any(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)len;
    (void)ctx;
    return ESP_OK;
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
