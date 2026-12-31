#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "nomi/config_json.h"

static void set_default_value(const core_config_setting_t *setting,
                              core_config_value_t *value)
{
    value->id = setting->id;
    value->reset_to_default = false;
    value->type = setting->type;
    switch (setting->type) {
    case CORE_CFG_TYPE_BOOL:
        value->b = setting->default_bool;
        break;
    case CORE_CFG_TYPE_INT:
        value->i = setting->default_int;
        break;
    case CORE_CFG_TYPE_NUMBER:
        value->n = setting->default_number;
        break;
    case CORE_CFG_TYPE_STRING:
    case CORE_CFG_TYPE_ENUM:
        value->s = setting->default_string;
        break;
    }
}

void core_config_doc_init_defaults(const core_config_setting_t *settings, size_t count,
                                   core_config_doc_t *doc)
{
    if (doc == NULL) {
        return;
    }
    memset(doc, 0, sizeof *doc);
    if (settings == NULL || count > CORE_CONFIG_MAX_SETTINGS) {
        return;
    }
    doc->count = count;
    for (size_t i = 0; i < count; ++i) {
        doc->values[i].id = settings[i].id;
        doc->values[i].reset_to_default = false;
        doc->values[i].type = settings[i].type;
        doc->present[i] = settings[i].has_default;
        if (settings[i].has_default) {
            set_default_value(&settings[i], &doc->values[i]);
        }
    }
}

void core_config_doc_free(core_config_doc_t *doc)
{
    if (doc == NULL) {
        return;
    }
    for (size_t i = 0; i < doc->count && i < CORE_CONFIG_MAX_SETTINGS; ++i) {
        free(doc->owned_strings[i]);
    }
    memset(doc, 0, sizeof *doc);
}

esp_err_t core_config_doc_copy(core_config_doc_t *dst, const core_config_doc_t *src)
{
    if (dst == NULL || src == NULL || src->count > CORE_CONFIG_MAX_SETTINGS) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    *dst = *src;
    memset(dst->owned_strings, 0, sizeof dst->owned_strings);
    for (size_t i = 0; i < src->count; ++i) {
        if (src->owned_strings[i] != NULL) {
            size_t length = strlen(src->owned_strings[i]);
            char *copy = malloc(length + 1);
            if (copy == NULL) {
                for (size_t j = 0; j < i; ++j) {
                    free(dst->owned_strings[j]);
                }
                memset(dst->owned_strings, 0, sizeof dst->owned_strings);
                dst->count = 0;
                return ESP_ERR_NO_MEM;
            }
            memcpy(copy, src->owned_strings[i], length + 1);
            dst->owned_strings[i] = copy;
            dst->values[i].s = copy;
        } else {
            dst->values[i].s = src->values[i].s;
        }
    }
    return ESP_OK;
}

static bool json_u32(const cJSON *item, uint32_t min_value, uint32_t *out)
{
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble)
        || item->valuedouble < (double)min_value
        || item->valuedouble > (double)UINT32_MAX
        || floor(item->valuedouble) != item->valuedouble) {
        return false;
    }
    *out = (uint32_t)item->valuedouble;
    return true;
}

static bool has_duplicate_keys(const cJSON *object)
{
    for (const cJSON *a = object->child; a != NULL; a = a->next) {
        if (a->string == NULL) {
            continue;
        }
        for (const cJSON *b = a->next; b != NULL; b = b->next) {
            if (b->string != NULL && strcmp(a->string, b->string) == 0) {
                return true;
            }
        }
    }
    return false;
}

static bool contains_nul_escape(const uint8_t *data, size_t len)
{
    bool in_string = false;
    for (size_t i = 0; i < len; ++i) {
        uint8_t c = data[i];
        if (c == 0) {
            return true;
        }
        if (!in_string) {
            if (c == '"') {
                in_string = true;
            }
            continue;
        }
        if (c == '"') {
            in_string = false;
            continue;
        }
        if (c == '\\' && i + 1 < len) {
            if (data[i + 1] == 'u' && i + 5 < len && data[i + 2] == '0'
                && data[i + 3] == '0' && data[i + 4] == '0' && data[i + 5] == '0') {
                return true;
            }
            ++i;
        }
    }
    return false;
}

static bool parse_json(const uint8_t *data, size_t len, cJSON **out_root)
{
    if (data == NULL || len == 0 || out_root == NULL || contains_nul_escape(data, len)) {
        return false;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts((const char *)data, len, &end, 0);
    if (root == NULL || end == NULL) {
        if (root != NULL) {
            cJSON_Delete(root);
        }
        return false;
    }
    size_t offset = (size_t)(end - (const char *)data);
    while (offset < len) {
        char c = (char)data[offset];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            cJSON_Delete(root);
            return false;
        }
        ++offset;
    }
    *out_root = root;
    return offset == len;
}

static bool value_to_json(cJSON *values, const core_config_setting_t *setting,
                          const core_config_value_t *value)
{
    switch (setting->type) {
    case CORE_CFG_TYPE_BOOL:
        return cJSON_AddBoolToObject(values, setting->id, value->b) != NULL;
    case CORE_CFG_TYPE_INT:
        return cJSON_AddNumberToObject(values, setting->id, (double)value->i) != NULL;
    case CORE_CFG_TYPE_NUMBER:
        if (!isfinite(value->n)) {
            return false;
        }
        return cJSON_AddNumberToObject(values, setting->id, value->n) != NULL;
    case CORE_CFG_TYPE_STRING:
    case CORE_CFG_TYPE_ENUM:
        if (value->s == NULL) {
            return false;
        }
        return cJSON_AddStringToObject(values, setting->id, value->s) != NULL;
    }
    return false;
}

static esp_err_t encode_document(const core_config_doc_t *doc, const char *format,
                                 const char *app_id,
                                 const core_config_setting_t *settings, size_t count,
                                 size_t file_limit, size_t values_limit,
                                 char *out, size_t out_size, size_t *out_len)
{
    if (doc == NULL || (count > 0 && settings == NULL) || out == NULL
        || out_len == NULL || count > CORE_CONFIG_MAX_SETTINGS
        || doc->count != count || format == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (app_id != NULL && app_id[0] == '\0') {
        return ESP_ERR_NOMI_VALIDATION;
    }
    for (size_t i = 0; i < count; ++i) {
        if (doc->values[i].type != settings[i].type) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        if (!doc->present[i] && app_id != NULL) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        if (!doc->present[i]) {
            continue;
        }
        if ((settings[i].type == CORE_CFG_TYPE_STRING
             || settings[i].type == CORE_CFG_TYPE_ENUM) && doc->values[i].s == NULL) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        if (settings[i].type == CORE_CFG_TYPE_NUMBER && !isfinite(doc->values[i].n)) {
            return ESP_ERR_NOMI_VALIDATION;
        }
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *values = NULL;
    bool ok = cJSON_AddStringToObject(root, "format", format) != NULL
              && cJSON_AddNumberToObject(root, "format_version", 1) != NULL;
    if (ok && app_id != NULL) {
        ok = cJSON_AddStringToObject(root, "app_id", app_id) != NULL;
    }
    if (ok) {
        ok = cJSON_AddNumberToObject(root, "schema_version", (double)doc->schema_version)
             != NULL
             && cJSON_AddNumberToObject(root, "generation", (double)doc->generation)
                    != NULL;
    }
    if (ok) {
        values = cJSON_AddObjectToObject(root, "values");
        ok = values != NULL;
    }
    for (size_t i = 0; ok && i < count; ++i) {
        if (doc->present[i]) {
            ok = value_to_json(values, &settings[i], &doc->values[i]);
        }
    }
    char *values_text = NULL;
    if (ok) {
        values_text = cJSON_PrintUnformatted(values);
        ok = values_text != NULL;
    }
    if (ok && values_limit > 0 && strlen(values_text) > values_limit) {
        cJSON_free(values_text);
        cJSON_Delete(root);
        return ESP_ERR_NOMI_QUOTA;
    }
    char *text = NULL;
    if (ok) {
        text = cJSON_PrintUnformatted(root);
        ok = text != NULL;
    }
    cJSON_free(values_text);
    cJSON_Delete(root);
    if (!ok) {
        return ESP_ERR_NO_MEM;
    }
    size_t text_len = strlen(text);
    if (text_len > file_limit) {
        cJSON_free(text);
        return ESP_ERR_NOMI_QUOTA;
    }
    if (out_size <= text_len) {
        *out_len = text_len;
        cJSON_free(text);
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    memcpy(out, text, text_len + 1);
    *out_len = text_len;
    cJSON_free(text);
    return ESP_OK;
}

esp_err_t core_config_json_encode_core(const core_config_doc_t *doc,
                                       const core_config_setting_t *settings,
                                       size_t count, char *out, size_t out_size,
                                       size_t *out_len)
{
    return encode_document(doc, "nomi.core-config", NULL, settings, count,
                           CORE_CONFIG_CORE_BLOB_MAX, 0, out, out_size, out_len);
}

esp_err_t core_config_json_encode_app(const core_config_doc_t *doc, const char *app_id,
                                      const core_config_setting_t *settings,
                                      size_t count, char *out, size_t out_size,
                                      size_t *out_len)
{
    if (app_id == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return encode_document(doc, "nomi.app-config", app_id, settings, count,
                           CORE_CONFIG_APP_FILE_MAX, CORE_CONFIG_APP_VALUES_MAX, out,
                           out_size, out_len);
}

static bool enum_value_valid(const core_config_setting_t *setting, const char *value)
{
    if (value == NULL || setting->options == NULL) {
        return false;
    }
    for (uint8_t i = 0; i < setting->option_count; ++i) {
        if (strcmp(setting->options[i].value, value) == 0) {
            return true;
        }
    }
    return false;
}

static esp_err_t apply_json_value(core_config_doc_t *doc, size_t index,
                                  const core_config_setting_t *setting,
                                  const cJSON *item)
{
    core_config_value_t *value = &doc->values[index];
    switch (setting->type) {
    case CORE_CFG_TYPE_BOOL:
        if (cJSON_IsBool(item)) {
            value->b = cJSON_IsTrue(item);
            doc->present[index] = true;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_INT:
        if (cJSON_IsNumber(item) && isfinite(item->valuedouble)
            && floor(item->valuedouble) == item->valuedouble
            && item->valuedouble >= (double)setting->min_int
            && item->valuedouble <= (double)setting->max_int) {
            value->i = (int32_t)item->valuedouble;
            doc->present[index] = true;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_NUMBER:
        if (cJSON_IsNumber(item) && isfinite(item->valuedouble)
            && isfinite(setting->min_number) && isfinite(setting->max_number)
            && item->valuedouble >= setting->min_number
            && item->valuedouble <= setting->max_number) {
            value->n = item->valuedouble;
            doc->present[index] = true;
        }
        return ESP_OK;
    case CORE_CFG_TYPE_STRING:
    case CORE_CFG_TYPE_ENUM:
        if (!cJSON_IsString(item) || item->valuestring == NULL) {
            return ESP_OK;
        }
        if (setting->type == CORE_CFG_TYPE_ENUM
            && !enum_value_valid(setting, item->valuestring)) {
            return ESP_OK;
        }
        if (setting->type == CORE_CFG_TYPE_STRING
            && strlen(item->valuestring) > setting->max_length) {
            return ESP_OK;
        }
        size_t length = strlen(item->valuestring);
        char *copy = malloc(length + 1);
        if (copy == NULL) {
            return ESP_ERR_NO_MEM;
        }
        memcpy(copy, item->valuestring, length + 1);
        free(doc->owned_strings[index]);
        doc->owned_strings[index] = copy;
        value->s = copy;
        doc->present[index] = true;
        return ESP_OK;
    }
    return ESP_OK;
}

static esp_err_t decode_document(const uint8_t *data, size_t len, const char *format,
                                 const char *app_id,
                                 const core_config_setting_t *settings, size_t count,
                                 uint32_t supported_schema_version,
                                 size_t file_limit, size_t values_limit,
                                 core_config_doc_t *out)
{
    if (data == NULL || out == NULL || len == 0 || len > file_limit
        || format == NULL || count > CORE_CONFIG_MAX_SETTINGS
        || (count > 0 && settings == NULL)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    cJSON *root = NULL;
    if (!parse_json(data, len, &root) || !cJSON_IsObject(root)) {
        if (root != NULL) {
            cJSON_Delete(root);
        }
        return ESP_ERR_NOMI_VALIDATION;
    }
    const cJSON *format_item = cJSON_GetObjectItemCaseSensitive(root, "format");
    const cJSON *format_version_item = cJSON_GetObjectItemCaseSensitive(root, "format_version");
    const cJSON *schema_version_item = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    const cJSON *generation_item = cJSON_GetObjectItemCaseSensitive(root, "generation");
    const cJSON *app_id_item = cJSON_GetObjectItemCaseSensitive(root, "app_id");
    const cJSON *values_item = cJSON_GetObjectItemCaseSensitive(root, "values");
    uint32_t format_version = 0;
    uint32_t schema_version = 0;
    uint32_t generation = 0;
    if (!cJSON_IsString(format_item) || format_item->valuestring == NULL
        || strcmp(format_item->valuestring, format) != 0
        || !json_u32(format_version_item, 1, &format_version)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    bool future_format = format_version > 1;
    bool future_schema = false;
    if (!json_u32(schema_version_item, 1, &schema_version)) {
        if (!future_format) {
            cJSON_Delete(root);
            return ESP_ERR_NOMI_VALIDATION;
        }
        schema_version = 0;
    } else if (!future_format && schema_version > supported_schema_version) {
        future_schema = true;
    }
    bool read_only = future_format || future_schema;
    if (!json_u32(generation_item, 0, &generation)) {
        if (!read_only) {
            cJSON_Delete(root);
            return ESP_ERR_NOMI_VALIDATION;
        }
        generation = 0;
    }
    if (app_id != NULL && !future_format
        && (!cJSON_IsString(app_id_item) || app_id_item->valuestring == NULL
            || strcmp(app_id_item->valuestring, app_id) != 0)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!read_only && !cJSON_IsObject(values_item)) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!read_only && (has_duplicate_keys(root)
                       || has_duplicate_keys(values_item))) {
        cJSON_Delete(root);
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!read_only && cJSON_IsObject(values_item) && values_limit > 0) {
        char *values_text = cJSON_PrintUnformatted(values_item);
        if (values_text == NULL) {
            cJSON_Delete(root);
            return ESP_ERR_NO_MEM;
        }
        size_t values_len = strlen(values_text);
        cJSON_free(values_text);
        if (values_len > values_limit) {
            cJSON_Delete(root);
            return ESP_ERR_NOMI_VALIDATION;
        }
    }

    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, count, &doc);
    doc.schema_version = schema_version;
    doc.generation = generation;
    doc.read_only = read_only;
    if (cJSON_IsObject(values_item)) {
        for (size_t i = 0; i < count; ++i) {
            const cJSON *item =
                cJSON_GetObjectItemCaseSensitive(values_item, settings[i].id);
            if (item != NULL) {
                esp_err_t error = apply_json_value(&doc, i, &settings[i], item);
                if (error != ESP_OK) {
                    core_config_doc_free(&doc);
                    cJSON_Delete(root);
                    return error;
                }
            }
        }
    }
    cJSON_Delete(root);
    *out = doc;
    return ESP_OK;
}

esp_err_t core_config_json_decode_core(const uint8_t *data, size_t len,
                                       const core_config_setting_t *settings,
                                       size_t count, uint32_t supported_schema_version,
                                       core_config_doc_t *out)
{
    return decode_document(data, len, "nomi.core-config", NULL, settings, count,
                           supported_schema_version, CORE_CONFIG_CORE_BLOB_MAX, 0, out);
}

esp_err_t core_config_json_decode_app(const uint8_t *data, size_t len, const char *app_id,
                                      const core_config_setting_t *settings,
                                      size_t count, uint32_t supported_schema_version,
                                      core_config_doc_t *out)
{
    if (app_id == NULL || app_id[0] == '\0') {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return decode_document(data, len, "nomi.app-config", app_id, settings, count,
                           supported_schema_version, CORE_CONFIG_APP_FILE_MAX,
                           CORE_CONFIG_APP_VALUES_MAX, out);
}

bool core_config_json_parse_strict(const uint8_t *data, size_t len, cJSON **out_root)
{
    return parse_json(data, len, out_root);
}

bool core_config_json_u32(const cJSON *item, uint32_t min_value, uint32_t *out)
{
    return json_u32(item, min_value, out);
}

bool core_config_json_has_duplicate_keys(const cJSON *object)
{
    return object != NULL && has_duplicate_keys(object);
}
