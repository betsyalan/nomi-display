#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/config_internal.h"
#include "nomi/config_json.h"

#define CORE_CONFIG_NVS_NAMESPACE "nomi_cfg"
#define CORE_CONFIG_NVS_CORE_KEY "core"

typedef struct {
    char app_id[25];
    uint32_t settings_version;
    const core_config_setting_t *settings;
    size_t count;
    core_config_doc_t doc;
    bool read_only;
} app_entry_t;

typedef struct {
    core_config_listener_fn_t listener;
    void *ctx;
} listener_entry_t;

static bool g_configured;
static const core_storage_nvs_backend_t *g_nvs;
static core_config_doc_t g_core;
static app_entry_t *g_apps;
static size_t g_app_count;
static size_t g_app_capacity;
static listener_entry_t *g_listeners;
static size_t g_listener_count;
static size_t g_listener_capacity;

static int find_setting_index(const core_config_setting_t *settings, size_t count,
                              const char *id)
{
    if (settings == NULL || id == NULL) {
        return -1;
    }
    for (size_t i = 0; i < count; ++i) {
        if (settings[i].id != NULL && strcmp(settings[i].id, id) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void clear_owned_string(core_config_doc_t *doc, size_t index)
{
    if (doc->owned_strings[index] != NULL) {
        free(doc->owned_strings[index]);
        doc->owned_strings[index] = NULL;
    }
}

static void set_default_value(core_config_doc_t *doc, size_t index,
                              const core_config_setting_t *setting)
{
    clear_owned_string(doc, index);
    core_config_value_t *value = &doc->values[index];
    value->id = setting->id;
    value->reset_to_default = false;
    value->type = setting->type;
    doc->present[index] = setting->has_default;
    if (!setting->has_default) {
        value->b = false;
        value->i = 0;
        value->n = 0.0;
        value->s = NULL;
        return;
    }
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

static bool core_pair_valid(const core_config_doc_t *doc,
                            const core_config_setting_t *settings, size_t count)
{
    int latitude = find_setting_index(settings, count, "weather_latitude");
    int longitude = find_setting_index(settings, count, "weather_longitude");
    if (latitude < 0 || longitude < 0) {
        return true;
    }
    return doc->present[latitude] == doc->present[longitude];
}

static void normalize_core_pair(core_config_doc_t *doc,
                                const core_config_setting_t *settings, size_t count)
{
    if (core_pair_valid(doc, settings, count)) {
        return;
    }
    int latitude = find_setting_index(settings, count, "weather_latitude");
    int longitude = find_setting_index(settings, count, "weather_longitude");
    clear_owned_string(doc, (size_t)latitude);
    clear_owned_string(doc, (size_t)longitude);
    doc->present[latitude] = false;
    doc->present[longitude] = false;
    doc->values[latitude].n = 0.0;
    doc->values[longitude].n = 0.0;
}

static void clear_engine_state(void)
{
    for (size_t i = 0; i < g_app_count; ++i) {
        core_config_doc_free(&g_apps[i].doc);
    }
    free(g_apps);
    g_apps = NULL;
    g_app_count = 0;
    g_app_capacity = 0;
    free(g_listeners);
    g_listeners = NULL;
    g_listener_count = 0;
    g_listener_capacity = 0;
    core_config_doc_free(&g_core);
    g_nvs = NULL;
    g_configured = false;
}

static bool nvs_backend_valid(const core_storage_nvs_backend_t *backend)
{
    return backend != NULL && backend->get_blob != NULL && backend->set_blob != NULL
           && backend->commit != NULL;
}

esp_err_t core_config_configure(const core_config_config_t *config)
{
    if (config == NULL || !nvs_backend_valid(config->nvs)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t count = 0;
    const core_config_setting_t *schema = core_config_core_schema(&count);
    core_config_doc_t new_core;
    core_config_doc_init_defaults(schema, count, &new_core);
    new_core.schema_version = CORE_CONFIG_CORE_SCHEMA_VERSION;
    new_core.generation = 0;
    new_core.read_only = false;

    uint8_t *buffer = malloc(CORE_CONFIG_CORE_BLOB_MAX);
    if (buffer == NULL) {
        core_config_doc_free(&new_core);
        return ESP_ERR_NO_MEM;
    }
    size_t blob_len = CORE_CONFIG_CORE_BLOB_MAX;
    esp_err_t error = core_storage_nvs_read(config->nvs, CORE_CONFIG_NVS_NAMESPACE,
                                            CORE_CONFIG_NVS_CORE_KEY, buffer,
                                            &blob_len);
    if (error == ESP_OK) {
        core_config_doc_t loaded;
        esp_err_t decoded = core_config_json_decode_core(
            buffer, blob_len, schema, count, CORE_CONFIG_CORE_SCHEMA_VERSION, &loaded);
        if (decoded == ESP_OK) {
            normalize_core_pair(&loaded, schema, count);
            core_config_doc_free(&new_core);
            new_core = loaded;
        }
    }
    free(buffer);
    clear_engine_state();
    g_core = new_core;
    g_nvs = config->nvs;
    g_configured = true;
    return ESP_OK;
}

esp_err_t core_config_add_listener(core_config_listener_fn_t listener, void *ctx)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (listener == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (g_listener_count == g_listener_capacity) {
        size_t capacity = g_listener_capacity == 0 ? 4 : g_listener_capacity * 2;
        listener_entry_t *grown = realloc(g_listeners, capacity * sizeof *grown);
        if (grown == NULL) {
            return ESP_ERR_NO_MEM;
        }
        g_listeners = grown;
        g_listener_capacity = capacity;
    }
    g_listeners[g_listener_count].listener = listener;
    g_listeners[g_listener_count].ctx = ctx;
    g_listener_count += 1;
    return ESP_OK;
}

static esp_err_t core_value_index(const char *id, core_cfg_type_t type,
                                  size_t *out_index)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (id == NULL || out_index == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t count = 0;
    const core_config_setting_t *schema = core_config_core_schema(&count);
    int index = find_setting_index(schema, count, id);
    if (index < 0) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (schema[index].type != type) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!g_core.present[index]) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    *out_index = (size_t)index;
    return ESP_OK;
}

esp_err_t core_config_get_core_bool(const char *id, bool *out)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (id == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t index = 0;
    esp_err_t error = core_value_index(id, CORE_CFG_TYPE_BOOL, &index);
    if (error != ESP_OK) {
        return error;
    }
    *out = g_core.values[index].b;
    return ESP_OK;
}

esp_err_t core_config_get_core_int(const char *id, int32_t *out)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (id == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t index = 0;
    esp_err_t error = core_value_index(id, CORE_CFG_TYPE_INT, &index);
    if (error != ESP_OK) {
        return error;
    }
    *out = g_core.values[index].i;
    return ESP_OK;
}

esp_err_t core_config_get_core_number(const char *id, double *out)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (id == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t index = 0;
    esp_err_t error = core_value_index(id, CORE_CFG_TYPE_NUMBER, &index);
    if (error != ESP_OK) {
        return error;
    }
    *out = g_core.values[index].n;
    return ESP_OK;
}

static esp_err_t get_core_text(const char *id, core_cfg_type_t type, char *out,
                               size_t *inout_len)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (id == NULL || out == NULL || inout_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    size_t index = 0;
    esp_err_t error = core_value_index(id, type, &index);
    if (error != ESP_OK) {
        return error;
    }
    const char *text = g_core.values[index].s;
    if (text == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    size_t required = strlen(text) + 1;
    if (*inout_len < required) {
        *inout_len = required;
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    memcpy(out, text, required);
    *inout_len = required;
    return ESP_OK;
}

esp_err_t core_config_get_core_string(const char *id, char *out, size_t *inout_len)
{
    return get_core_text(id, CORE_CFG_TYPE_STRING, out, inout_len);
}

esp_err_t core_config_get_core_enum(const char *id, char *out, size_t *inout_len)
{
    return get_core_text(id, CORE_CFG_TYPE_ENUM, out, inout_len);
}

esp_err_t core_config_get_core_generation(uint32_t *generation)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (generation == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    *generation = g_core.generation;
    return ESP_OK;
}

static esp_err_t apply_core_value(core_config_doc_t *doc, size_t index,
                                  const core_config_setting_t *setting,
                                  const core_config_value_t *value)
{
    if (value->reset_to_default) {
        set_default_value(doc, index, setting);
        return ESP_OK;
    }
    core_config_value_t *target = &doc->values[index];
    if (setting->type == CORE_CFG_TYPE_STRING || setting->type == CORE_CFG_TYPE_ENUM) {
        size_t length = strlen(value->s);
        char *copy = malloc(length + 1);
        if (copy == NULL) {
            return ESP_ERR_NO_MEM;
        }
        memcpy(copy, value->s, length + 1);
        clear_owned_string(doc, index);
        doc->owned_strings[index] = copy;
        target->s = copy;
    } else if (setting->type == CORE_CFG_TYPE_BOOL) {
        target->b = value->b;
    } else if (setting->type == CORE_CFG_TYPE_INT) {
        target->i = value->i;
    } else {
        target->n = value->n;
    }
    target->id = setting->id;
    target->type = setting->type;
    target->reset_to_default = false;
    doc->present[index] = true;
    return ESP_OK;
}

static void notify_listeners(const char *app_id)
{
    for (size_t i = 0; i < g_listener_count; ++i) {
        g_listeners[i].listener(app_id, g_listeners[i].ctx);
    }
}

esp_err_t core_config_core_patch(uint32_t schema_version,
                                 bool has_expected_generation,
                                 uint32_t expected_generation,
                                 const core_config_value_t *values, size_t count,
                                 core_config_patch_result_t *result)
{
    if (!g_configured) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (result == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    result->generation = g_core.generation;
    result->schema_version = CORE_CONFIG_CORE_SCHEMA_VERSION;
    if (schema_version != CORE_CONFIG_CORE_SCHEMA_VERSION || g_core.read_only) {
        return ESP_ERR_NOMI_SCHEMA_VERSION;
    }
    if (has_expected_generation && expected_generation != g_core.generation) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    if (values == NULL && count > 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (count == 0) {
        return ESP_OK;
    }
    size_t schema_count = 0;
    const core_config_setting_t *schema = core_config_core_schema(&schema_count);
    for (size_t i = 0; i < count; ++i) {
        if (core_config_validate_value(schema, schema_count, &values[i])
            != ESP_OK) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(values[j].id, values[i].id) == 0) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    if (g_core.generation == UINT32_MAX) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    core_config_doc_t next;
    esp_err_t error = core_config_doc_copy(&next, &g_core);
    if (error != ESP_OK) {
        return error;
    }
    for (size_t i = 0; i < count; ++i) {
        int index = find_setting_index(schema, schema_count, values[i].id);
        error = apply_core_value(&next, (size_t)index, &schema[index], &values[i]);
        if (error != ESP_OK) {
            core_config_doc_free(&next);
            return error;
        }
    }
    if (!core_pair_valid(&next, schema, schema_count)) {
        core_config_doc_free(&next);
        return ESP_ERR_NOMI_VALIDATION;
    }
    next.generation = g_core.generation + 1;
    next.schema_version = CORE_CONFIG_CORE_SCHEMA_VERSION;
    next.read_only = false;
    uint8_t *buffer = malloc(CORE_CONFIG_CORE_BLOB_MAX);
    if (buffer == NULL) {
        core_config_doc_free(&next);
        return ESP_ERR_NO_MEM;
    }
    size_t encoded_len = 0;
    error = core_config_json_encode_core(&next, schema, schema_count, (char *)buffer,
                                         CORE_CONFIG_CORE_BLOB_MAX, &encoded_len);
    if (error == ESP_OK) {
        error = core_storage_nvs_write(g_nvs, CORE_CONFIG_NVS_NAMESPACE,
                                       CORE_CONFIG_NVS_CORE_KEY, buffer, encoded_len);
    }
    free(buffer);
    if (error != ESP_OK) {
        core_config_doc_free(&next);
        return error;
    }
    core_config_doc_free(&g_core);
    g_core = next;
    result->generation = g_core.generation;
    result->schema_version = CORE_CONFIG_CORE_SCHEMA_VERSION;
    notify_listeners(NULL);
    return ESP_OK;
}
