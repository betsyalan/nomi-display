#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "nomi/config_internal.h"
#include "nomi/config_json.h"
#include "nomi/storage_internal.h"

#define APPS_STATE_FORMAT "nomi.apps-state"
#define APPS_STATE_FORMAT_VERSION 1u
#define APPS_STATE_NVS_NAME "nomi_cfg"
#define APPS_STATE_NVS_KEY "apps"

static char *dup_string(const char *text)
{
    if (text == NULL) {
        return NULL;
    }
    size_t len = strlen(text) + 1;
    char *copy = malloc(len);
    if (copy != NULL) {
        memcpy(copy, text, len);
    }
    return copy;
}

static bool app_id_valid(const char *id)
{
    if (id == NULL) {
        return false;
    }
    size_t len = strlen(id);
    if (len == 0 || len > CORE_CONFIG_APP_ID_MAX_LEN) {
        return false;
    }
    if (id[0] < 'a' || id[0] > 'z') {
        return false;
    }
    for (size_t i = 1; i < len; ++i) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return true;
}

void core_config_apps_state_free(core_config_apps_state_t *state)
{
    if (state == NULL) {
        return;
    }
    free(state->current);
    for (size_t i = 0; i < state->enabled_count; ++i) {
        free(state->enabled[i].app_id);
    }
    free(state->enabled);
    for (size_t i = 0; i < state->order_count; ++i) {
        free(state->order[i]);
    }
    free(state->order);
    memset(state, 0, sizeof *state);
}

static esp_err_t append_enabled(core_config_apps_state_t *state, const char *id,
                                bool enabled)
{
    char *copy = dup_string(id);
    if (copy == NULL) {
        return ESP_ERR_NO_MEM;
    }
    core_config_app_enabled_t *grown =
        realloc(state->enabled, (state->enabled_count + 1) * sizeof *grown);
    if (grown == NULL) {
        free(copy);
        return ESP_ERR_NO_MEM;
    }
    state->enabled = grown;
    state->enabled[state->enabled_count].app_id = copy;
    state->enabled[state->enabled_count].enabled = enabled;
    state->enabled_count += 1;
    return ESP_OK;
}

static esp_err_t append_order(core_config_apps_state_t *state, const char *id)
{
    char *copy = dup_string(id);
    if (copy == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char **grown = realloc(state->order, (state->order_count + 1) * sizeof *grown);
    if (grown == NULL) {
        free(copy);
        return ESP_ERR_NO_MEM;
    }
    state->order = grown;
    state->order[state->order_count] = copy;
    state->order_count += 1;
    return ESP_OK;
}

static bool order_contains(const core_config_apps_state_t *state, const char *id)
{
    for (size_t i = 0; i < state->order_count; ++i) {
        if (strcmp(state->order[i], id) == 0) {
            return true;
        }
    }
    return false;
}

static esp_err_t decode_state(const uint8_t *data, size_t len,
                              core_config_apps_state_t *out)
{
    if (data == NULL || len == 0 || len > CORE_CONFIG_APPS_STATE_MAX || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    cJSON *root = NULL;
    esp_err_t error = ESP_ERR_NOMI_VALIDATION;
    core_config_apps_state_t state;
    memset(&state, 0, sizeof state);
    if (!core_config_json_parse_strict(data, len, &root) || !cJSON_IsObject(root)) {
        goto done;
    }
    const cJSON *format_item = cJSON_GetObjectItemCaseSensitive(root, "format");
    const cJSON *format_version_item =
        cJSON_GetObjectItemCaseSensitive(root, "format_version");
    uint32_t format_version = 0;
    if (!cJSON_IsString(format_item) || format_item->valuestring == NULL
        || strcmp(format_item->valuestring, APPS_STATE_FORMAT) != 0
        || !core_config_json_u32(format_version_item, 1, &format_version)) {
        goto done;
    }
    if (format_version > APPS_STATE_FORMAT_VERSION) {
        error = ESP_ERR_NOMI_SCHEMA_VERSION;
        goto done;
    }
    if (core_config_json_has_duplicate_keys(root)) {
        goto done;
    }

    const cJSON *generation_item = cJSON_GetObjectItemCaseSensitive(root, "generation");
    if (generation_item != NULL
        && !core_config_json_u32(generation_item, 0, &state.generation)) {
        goto done;
    }
    const cJSON *current_item = cJSON_GetObjectItemCaseSensitive(root, "current");
    if (current_item != NULL && !cJSON_IsNull(current_item)) {
        if (!cJSON_IsString(current_item) || current_item->valuestring == NULL
            || !app_id_valid(current_item->valuestring)) {
            goto done;
        }
        state.current = dup_string(current_item->valuestring);
        if (state.current == NULL) {
            error = ESP_ERR_NO_MEM;
            goto done;
        }
    }
    const cJSON *enabled_item = cJSON_GetObjectItemCaseSensitive(root, "enabled");
    if (enabled_item != NULL) {
        if (!cJSON_IsObject(enabled_item)
            || core_config_json_has_duplicate_keys(enabled_item)) {
            goto done;
        }
        for (const cJSON *item = enabled_item->child; item != NULL; item = item->next) {
            if (item->string == NULL || !app_id_valid(item->string)
                || !cJSON_IsBool(item)) {
                goto done;
            }
            error = append_enabled(&state, item->string, cJSON_IsTrue(item));
            if (error != ESP_OK) {
                goto done;
            }
        }
    }
    const cJSON *order_item = cJSON_GetObjectItemCaseSensitive(root, "order");
    if (order_item != NULL) {
        if (!cJSON_IsArray(order_item)) {
            goto done;
        }
        const cJSON *item = NULL;
        cJSON_ArrayForEach(item, order_item) {
            if (!cJSON_IsString(item) || item->valuestring == NULL
                || !app_id_valid(item->valuestring)
                || order_contains(&state, item->valuestring)) {
                goto done;
            }
            error = append_order(&state, item->valuestring);
            if (error != ESP_OK) {
                goto done;
            }
        }
    }
    *out = state;
    memset(&state, 0, sizeof state);
    error = ESP_OK;

done:
    core_config_apps_state_free(&state);
    cJSON_Delete(root);
    return error;
}

static esp_err_t validate_state(const core_config_apps_state_t *state)
{
    if (state->current != NULL && !app_id_valid(state->current)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    for (size_t i = 0; i < state->enabled_count; ++i) {
        if (state->enabled[i].app_id == NULL
            || !app_id_valid(state->enabled[i].app_id)) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(state->enabled[j].app_id, state->enabled[i].app_id) == 0) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    for (size_t i = 0; i < state->order_count; ++i) {
        if (state->order[i] == NULL || !app_id_valid(state->order[i])) {
            return ESP_ERR_NOMI_VALIDATION;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(state->order[j], state->order[i]) == 0) {
                return ESP_ERR_NOMI_VALIDATION;
            }
        }
    }
    return ESP_OK;
}

static esp_err_t encode_state(const core_config_apps_state_t *state,
                              uint32_t generation, char **out_text)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    bool ok = cJSON_AddStringToObject(root, "format", APPS_STATE_FORMAT) != NULL
              && cJSON_AddNumberToObject(root, "format_version",
                                         APPS_STATE_FORMAT_VERSION) != NULL
              && cJSON_AddNumberToObject(root, "generation", (double)generation)
                     != NULL;
    if (ok) {
        if (state->current == NULL) {
            ok = cJSON_AddNullToObject(root, "current") != NULL;
        } else {
            ok = cJSON_AddStringToObject(root, "current", state->current) != NULL;
        }
    }
    cJSON *enabled = NULL;
    if (ok) {
        enabled = cJSON_AddObjectToObject(root, "enabled");
        ok = enabled != NULL;
    }
    for (size_t i = 0; ok && i < state->enabled_count; ++i) {
        ok = cJSON_AddBoolToObject(enabled, state->enabled[i].app_id,
                                   state->enabled[i].enabled) != NULL;
    }
    cJSON *order = NULL;
    if (ok) {
        order = cJSON_AddArrayToObject(root, "order");
        ok = order != NULL;
    }
    for (size_t i = 0; ok && i < state->order_count; ++i) {
        cJSON *item = cJSON_CreateString(state->order[i]);
        if (item == NULL) {
            ok = false;
            break;
        }
        cJSON_AddItemToArray(order, item);
    }
    char *text = ok ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    if (text == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (strlen(text) > CORE_CONFIG_APPS_STATE_MAX) {
        cJSON_free(text);
        return ESP_ERR_NOMI_QUOTA;
    }
    *out_text = text;
    return ESP_OK;
}

static esp_err_t existing_state_check(const core_storage_nvs_backend_t *nvs)
{
    uint8_t *buffer = malloc(CORE_STORAGE_NVS_BLOB_MAX);
    if (buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    size_t len = CORE_STORAGE_NVS_BLOB_MAX;
    esp_err_t error = core_storage_nvs_read(nvs, APPS_STATE_NVS_NAME,
                                            APPS_STATE_NVS_KEY, buffer, &len);
    if (error == ESP_ERR_NOMI_NOT_FOUND) {
        free(buffer);
        return ESP_OK;
    }
    if (error == ESP_ERR_NOMI_BUFFER_TOO_SMALL) {
        /* Cannot inspect an oversized blob; never overwrite it. */
        free(buffer);
        return ESP_ERR_NOMI_SCHEMA_VERSION;
    }
    if (error != ESP_OK) {
        free(buffer);
        return error;
    }
    cJSON *root = NULL;
    if (core_config_json_parse_strict(buffer, len, &root) && cJSON_IsObject(root)) {
        const cJSON *format_item = cJSON_GetObjectItemCaseSensitive(root, "format");
        const cJSON *format_version_item =
            cJSON_GetObjectItemCaseSensitive(root, "format_version");
        uint32_t format_version = 0;
        if (cJSON_IsString(format_item) && format_item->valuestring != NULL
            && strcmp(format_item->valuestring, APPS_STATE_FORMAT) == 0
            && core_config_json_u32(format_version_item, 1, &format_version)
            && format_version > APPS_STATE_FORMAT_VERSION) {
            cJSON_Delete(root);
            free(buffer);
            return ESP_ERR_NOMI_SCHEMA_VERSION;
        }
    }
    cJSON_Delete(root);
    free(buffer);
    return ESP_OK;
}

esp_err_t core_config_apps_state_load(core_config_apps_state_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    memset(out, 0, sizeof *out);
    const core_storage_nvs_backend_t *nvs = core_config_internal_nvs();
    if (nvs == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    uint8_t *buffer = malloc(CORE_STORAGE_NVS_BLOB_MAX);
    if (buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    size_t len = CORE_STORAGE_NVS_BLOB_MAX;
    esp_err_t error = core_storage_nvs_read(nvs, APPS_STATE_NVS_NAME,
                                            APPS_STATE_NVS_KEY, buffer, &len);
    if (error == ESP_ERR_NOMI_NOT_FOUND) {
        free(buffer);
        return ESP_OK;
    }
    if (error == ESP_ERR_NOMI_BUFFER_TOO_SMALL) {
        /* An oversized blob is invalid for the v1 4 KiB limit; use defaults. */
        free(buffer);
        return ESP_OK;
    }
    if (error != ESP_OK) {
        free(buffer);
        return error;
    }
    if (len == 0 || len > CORE_CONFIG_APPS_STATE_MAX) {
        free(buffer);
        return ESP_OK;
    }
    core_config_apps_state_t loaded;
    memset(&loaded, 0, sizeof loaded);
    error = decode_state(buffer, len, &loaded);
    free(buffer);
    if (error == ESP_ERR_NOMI_SCHEMA_VERSION || error == ESP_ERR_NO_MEM) {
        core_config_apps_state_free(&loaded);
        return error;
    }
    if (error != ESP_OK) {
        core_config_apps_state_free(&loaded);
        return ESP_OK;
    }
    *out = loaded;
    return ESP_OK;
}

esp_err_t core_config_apps_state_save(const core_config_apps_state_t *state,
                                      uint32_t *out_generation)
{
    if (state == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    const core_storage_nvs_backend_t *nvs = core_config_internal_nvs();
    if (nvs == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    esp_err_t error = validate_state(state);
    if (error != ESP_OK) {
        return error;
    }
    if (state->generation == UINT32_MAX) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    error = existing_state_check(nvs);
    if (error != ESP_OK) {
        return error;
    }
    uint32_t next_generation = state->generation + 1;
    char *text = NULL;
    error = encode_state(state, next_generation, &text);
    if (error != ESP_OK) {
        return error;
    }
    error = core_storage_nvs_write(nvs, APPS_STATE_NVS_NAME, APPS_STATE_NVS_KEY,
                                   text, strlen(text));
    cJSON_free(text);
    if (error != ESP_OK) {
        return error;
    }
    if (out_generation != NULL) {
        *out_generation = next_generation;
    }
    return ESP_OK;
}
