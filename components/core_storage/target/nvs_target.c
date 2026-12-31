#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "nomi/storage_target.h"

static nvs_handle_t g_pending_handle;
static bool g_pending_handle_open;

static esp_err_t map_nvs_error(esp_err_t error)
{
    if (error == ESP_OK) {
        return ESP_OK;
    }
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (error == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    if (error == ESP_ERR_NVS_INVALID_LENGTH) {
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    return ESP_ERR_NOMI_STORAGE_IO;
}

static void close_pending_handle(void)
{
    if (g_pending_handle_open) {
        nvs_close(g_pending_handle);
        g_pending_handle_open = false;
    }
}

static esp_err_t nvs_target_get_blob(void *ctx, const char *name, const char *key,
                                     void *out, size_t *inout_len)
{
    (void)ctx;
    if (name == NULL || key == NULL || out == NULL || inout_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    nvs_handle_t handle;
    esp_err_t error = nvs_open(name, NVS_READONLY, &handle);
    if (error != ESP_OK) {
        return map_nvs_error(error);
    }
    size_t required = 0;
    error = nvs_get_blob(handle, key, NULL, &required);
    if (error != ESP_OK) {
        nvs_close(handle);
        return map_nvs_error(error);
    }
    if (*inout_len < required) {
        *inout_len = required;
        nvs_close(handle);
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    size_t actual = *inout_len;
    error = nvs_get_blob(handle, key, out, &actual);
    nvs_close(handle);
    if (error != ESP_OK) {
        return map_nvs_error(error);
    }
    *inout_len = actual;
    return ESP_OK;
}

static esp_err_t nvs_target_set_blob(void *ctx, const char *name, const char *key,
                                     const void *data, size_t len)
{
    (void)ctx;
    if (name == NULL || key == NULL || data == NULL || len == 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    close_pending_handle();
    nvs_handle_t handle;
    esp_err_t error = nvs_open(name, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        return map_nvs_error(error);
    }
    error = nvs_set_blob(handle, key, data, len);
    if (error != ESP_OK) {
        nvs_close(handle);
        return map_nvs_error(error);
    }
    g_pending_handle = handle;
    g_pending_handle_open = true;
    return ESP_OK;
}

static esp_err_t nvs_target_erase_key(void *ctx, const char *name, const char *key)
{
    (void)ctx;
    if (name == NULL || key == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    close_pending_handle();
    nvs_handle_t handle;
    esp_err_t error = nvs_open(name, NVS_READWRITE, &handle);
    if (error != ESP_OK) {
        return map_nvs_error(error);
    }
    error = nvs_erase_key(handle, key);
    if (error != ESP_OK) {
        nvs_close(handle);
        return map_nvs_error(error);
    }
    g_pending_handle = handle;
    g_pending_handle_open = true;
    return ESP_OK;
}

static esp_err_t nvs_target_commit(void *ctx)
{
    (void)ctx;
    if (!g_pending_handle_open) {
        return ESP_OK;
    }
    esp_err_t error = nvs_commit(g_pending_handle);
    close_pending_handle();
    return map_nvs_error(error);
}

static const core_storage_nvs_backend_t g_nvs_backend = {
    .ctx = NULL,
    .get_blob = nvs_target_get_blob,
    .set_blob = nvs_target_set_blob,
    .erase_key = nvs_target_erase_key,
    .commit = nvs_target_commit,
};

esp_err_t core_storage_target_nvs_init(void)
{
    close_pending_handle();
    return nvs_flash_init();
}

const core_storage_nvs_backend_t *core_storage_target_nvs_backend(void)
{
    return &g_nvs_backend;
}
