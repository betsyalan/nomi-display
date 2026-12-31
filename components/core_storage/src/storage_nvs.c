#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "nomi/storage_internal.h"

static bool nvs_name_key_valid(const char *name, const char *key)
{
    if (name == NULL || key == NULL || name[0] == '\0' || key[0] == '\0') {
        return false;
    }
    return strlen(name) <= CORE_STORAGE_NVS_NAME_MAX
           && strlen(key) <= CORE_STORAGE_NVS_KEY_MAX;
}

esp_err_t core_storage_nvs_read(const core_storage_nvs_backend_t *backend,
                                const char *name, const char *key,
                                void *out, size_t *inout_len)
{
    if (backend == NULL || backend->get_blob == NULL || out == NULL
        || inout_len == NULL || !nvs_name_key_valid(name, key)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return backend->get_blob(backend->ctx, name, key, out, inout_len);
}

esp_err_t core_storage_nvs_write(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key,
                                 const void *data, size_t len)
{
    if (backend == NULL || backend->set_blob == NULL || backend->commit == NULL
        || data == NULL || len == 0 || len > CORE_STORAGE_NVS_BLOB_MAX
        || !nvs_name_key_valid(name, key)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = backend->set_blob(backend->ctx, name, key, data, len);
    if (error != ESP_OK) {
        return error;
    }
    return backend->commit(backend->ctx);
}

esp_err_t core_storage_nvs_erase(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key)
{
    if (backend == NULL || backend->erase_key == NULL || backend->commit == NULL
        || !nvs_name_key_valid(name, key)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    esp_err_t error = backend->erase_key(backend->ctx, name, key);
    if (error != ESP_OK) {
        return error;
    }
    return backend->commit(backend->ctx);
}
