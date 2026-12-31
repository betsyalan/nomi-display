#ifndef NOMI_CONFIG_INTERNAL_H
#define NOMI_CONFIG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/config.h"
#include "nomi/storage_internal.h"

#define CORE_CONFIG_CORE_SCHEMA_VERSION 1u

typedef void (*core_config_listener_fn_t)(const char *app_id, void *ctx);

typedef struct {
    const core_storage_nvs_backend_t *nvs;
} core_config_config_t;

esp_err_t core_config_validate_settings(const core_config_setting_t *settings,
                                        size_t count,
                                        size_t max_count,
                                        bool require_defaults);
esp_err_t core_config_validate_value(const core_config_setting_t *settings,
                                     size_t count,
                                     const core_config_value_t *value);

const core_config_setting_t *core_config_core_schema(size_t *out_count);
esp_err_t core_config_configure(const core_config_config_t *config);
esp_err_t core_config_add_listener(core_config_listener_fn_t listener, void *ctx);

esp_err_t core_config_register_app(const char *app_id, uint32_t settings_version,
                                   const core_config_setting_t *settings, size_t count);
esp_err_t core_config_app_patch(const char *app_id, uint32_t schema_version,
                                bool has_expected_generation,
                                uint32_t expected_generation,
                                const core_config_value_t *values, size_t count,
                                core_config_patch_result_t *result);
esp_err_t core_config_core_patch(uint32_t schema_version,
                                 bool has_expected_generation,
                                 uint32_t expected_generation,
                                 const core_config_value_t *values, size_t count,
                                 core_config_patch_result_t *result);

#endif
