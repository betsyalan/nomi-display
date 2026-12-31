#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/storage_internal.h"

#define WEATHER_CACHE_PATH "/data/weather/cache.json"
#define WEATHER_CACHE_DIR "/data/weather"

static uint8_t s_weather_verify[CORE_STORAGE_WEATHER_CACHE_MAX];

esp_err_t core_storage_weather_cache_load(core_storage_validate_fn_t validate,
                                          void *validate_ctx, void *out_buf,
                                          size_t out_capacity, size_t *out_len,
                                          core_storage_recovery_source_t *out_source)
{
    const core_storage_backend_t *backend = core_storage_active_backend();
    if (backend == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (validate == NULL || out_buf == NULL || out_len == NULL
        || out_source == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    core_storage_file_t file = {0};
    file.backend = backend;
    file.path = WEATHER_CACHE_PATH;
    file.max_size = CORE_STORAGE_WEATHER_CACHE_MAX;
    file.validate = validate;
    file.validate_ctx = validate_ctx;
    return core_storage_managed_load(&file, out_buf, out_capacity, out_len,
                                     out_source);
}

esp_err_t core_storage_weather_cache_write(const void *data, size_t len,
                                           core_storage_validate_fn_t validate,
                                           void *validate_ctx)
{
    const core_storage_backend_t *backend = core_storage_active_backend();
    if (backend == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (data == NULL || validate == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (len > CORE_STORAGE_WEATHER_CACHE_MAX) {
        return ESP_ERR_NOMI_QUOTA;
    }
    size_t free_bytes = 0;
    esp_err_t error = backend->free_space(backend->ctx, "/data", &free_bytes);
    if (error != ESP_OK) {
        return error;
    }
    if (free_bytes < len + CORE_STORAGE_DATA_RESERVE_BYTES) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    error = backend->ensure_dir(backend->ctx, WEATHER_CACHE_DIR);
    if (error != ESP_OK) {
        return error;
    }
    core_storage_file_t file = {0};
    file.backend = backend;
    file.path = WEATHER_CACHE_PATH;
    file.max_size = CORE_STORAGE_WEATHER_CACHE_MAX;
    file.validate = validate;
    file.validate_ctx = validate_ctx;
    return core_storage_managed_write(&file, data, len, s_weather_verify,
                                      sizeof s_weather_verify);
}
