#ifndef NOMI_STORAGE_INTERNAL_H
#define NOMI_STORAGE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"
#include "nomi/storage.h"

#define CORE_STORAGE_MANAGED_PATH_MAX 256
#define CORE_STORAGE_APP_FILE_MAX 65536u
#define CORE_STORAGE_APP_QUOTA_BYTES (256u * 1024u)
#define CORE_STORAGE_APP_QUOTA_FILES 64u
#define CORE_STORAGE_DATA_RESERVE_BYTES (64u * 1024u)
#define CORE_STORAGE_APP_CONFIG_FILE_MAX (16u * 1024u)
#define CORE_STORAGE_WEATHER_CACHE_MAX (8u * 1024u)
#define CORE_STORAGE_NVS_NAME_MAX 15u
#define CORE_STORAGE_NVS_KEY_MAX 15u
#define CORE_STORAGE_NVS_BLOB_MAX (8u * 1024u)

typedef esp_err_t (*core_storage_validate_fn_t)(const uint8_t *data, size_t len,
                                                void *ctx);

typedef bool (*core_storage_app_registered_fn_t)(const char *app_id, void *ctx);

typedef struct {
    void *ctx;
    esp_err_t (*file_size)(void *ctx, const char *path, size_t *out_size);
    esp_err_t (*read_file)(void *ctx, const char *path, uint8_t *buf, size_t len,
                           size_t *out_len);
    esp_err_t (*write_file)(void *ctx, const char *path, const uint8_t *data,
                            size_t len);
    esp_err_t (*remove_file)(void *ctx, const char *path);
    esp_err_t (*rename_file)(void *ctx, const char *from, const char *to);
    esp_err_t (*dir_stats)(void *ctx, const char *path, size_t *out_bytes,
                           size_t *out_files);
    esp_err_t (*ensure_dir)(void *ctx, const char *path);
    esp_err_t (*free_space)(void *ctx, const char *path, size_t *out_free_bytes);
} core_storage_backend_t;

typedef struct {
    const core_storage_backend_t *backend;
    const char *path;
    size_t max_size;
    core_storage_validate_fn_t validate;
    void *validate_ctx;
} core_storage_file_t;

typedef enum {
    CORE_STORAGE_RECOVERY_SOURCE_NONE = 0,
    CORE_STORAGE_RECOVERY_SOURCE_MAIN,
    CORE_STORAGE_RECOVERY_SOURCE_TMP,
    CORE_STORAGE_RECOVERY_SOURCE_BAK
} core_storage_recovery_source_t;

/* data and verify_buf must not overlap; overlapping ranges return VALIDATION. */
esp_err_t core_storage_managed_write(const core_storage_file_t *file,
                                     const void *data, size_t len,
                                     void *verify_buf, size_t verify_capacity);

esp_err_t core_storage_managed_load(const core_storage_file_t *file,
                                    void *out_buf, size_t out_capacity,
                                    size_t *out_len,
                                    core_storage_recovery_source_t *out_source);

bool core_storage_app_id_valid(const char *app_id);
bool core_storage_rel_path_valid(const char *rel_path);
esp_err_t core_storage_build_area_path(const char *app_id, core_storage_area_t area,
                                       char *out, size_t out_size);
esp_err_t core_storage_build_app_path(const char *app_id, core_storage_area_t area,
                                      const char *rel_path, char *out, size_t out_size);
esp_err_t core_storage_build_app_config_path(const char *app_id, char *out,
                                             size_t out_size);

esp_err_t core_storage_app_config_load(const char *app_id,
                                       core_storage_validate_fn_t validate,
                                       void *validate_ctx, void *out_buf,
                                       size_t out_capacity, size_t *out_len,
                                       core_storage_recovery_source_t *out_source);
esp_err_t core_storage_app_config_write(const char *app_id, const void *data,
                                        size_t len,
                                        core_storage_validate_fn_t validate,
                                        void *validate_ctx);

esp_err_t core_storage_weather_cache_load(core_storage_validate_fn_t validate,
                                          void *validate_ctx, void *out_buf,
                                          size_t out_capacity, size_t *out_len,
                                          core_storage_recovery_source_t *out_source);
esp_err_t core_storage_weather_cache_write(const void *data, size_t len,
                                           core_storage_validate_fn_t validate,
                                           void *validate_ctx);

const core_storage_backend_t *core_storage_active_backend(void);

typedef struct {
    const core_storage_backend_t *backend;
    uint8_t *work_buf;
    size_t work_buf_size;
    core_storage_app_registered_fn_t app_registered;
    void *app_registered_ctx;
} core_storage_config_t;

esp_err_t core_storage_configure(const core_storage_config_t *config);

typedef struct {
    void *ctx;
    esp_err_t (*get_blob)(void *ctx, const char *name, const char *key,
                          void *out, size_t *inout_len);
    esp_err_t (*set_blob)(void *ctx, const char *name, const char *key,
                          const void *data, size_t len);
    esp_err_t (*erase_key)(void *ctx, const char *name, const char *key);
    esp_err_t (*commit)(void *ctx);
} core_storage_nvs_backend_t;

esp_err_t core_storage_nvs_read(const core_storage_nvs_backend_t *backend,
                                const char *name, const char *key,
                                void *out, size_t *inout_len);
esp_err_t core_storage_nvs_write(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key,
                                 const void *data, size_t len);
esp_err_t core_storage_nvs_erase(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key);

#endif
