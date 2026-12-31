#ifndef NOMI_CONFIG_JSON_H
#define NOMI_CONFIG_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/config.h"
#include "cJSON.h"

#define CORE_CONFIG_MAX_SETTINGS 32u
#define CORE_CONFIG_CORE_BLOB_MAX (8u * 1024u)
#define CORE_CONFIG_APP_FILE_MAX (16u * 1024u)
#define CORE_CONFIG_APP_VALUES_MAX (8u * 1024u)

typedef struct {
    core_config_value_t values[CORE_CONFIG_MAX_SETTINGS];
    bool present[CORE_CONFIG_MAX_SETTINGS];
    char *owned_strings[CORE_CONFIG_MAX_SETTINGS];
    size_t count;
    uint32_t schema_version;
    uint32_t generation;
    bool read_only;
} core_config_doc_t;

void core_config_doc_init_defaults(const core_config_setting_t *settings, size_t count,
                                   core_config_doc_t *doc);
void core_config_doc_free(core_config_doc_t *doc);
esp_err_t core_config_doc_copy(core_config_doc_t *dst, const core_config_doc_t *src);

/* out_len is the JSON text length (excluding the NUL terminator); on
 * BUFFER_TOO_SMALL it is set to the required text length. */
esp_err_t core_config_json_encode_core(const core_config_doc_t *doc,
                                       const core_config_setting_t *settings,
                                       size_t count, char *out, size_t out_size,
                                       size_t *out_len);
esp_err_t core_config_json_encode_app(const core_config_doc_t *doc, const char *app_id,
                                      const core_config_setting_t *settings,
                                      size_t count, char *out, size_t out_size,
                                      size_t *out_len);
esp_err_t core_config_json_decode_core(const uint8_t *data, size_t len,
                                       const core_config_setting_t *settings,
                                       size_t count, uint32_t supported_schema_version,
                                       core_config_doc_t *out);
esp_err_t core_config_json_decode_app(const uint8_t *data, size_t len, const char *app_id,
                                      const core_config_setting_t *settings,
                                      size_t count, uint32_t supported_schema_version,
                                      core_config_doc_t *out);

/* Strict JSON helpers shared by core_config's private serializers. */
bool core_config_json_parse_strict(const uint8_t *data, size_t len, cJSON **out_root);
bool core_config_json_u32(const cJSON *item, uint32_t min_value, uint32_t *out);
bool core_config_json_has_duplicate_keys(const cJSON *object);

#endif
