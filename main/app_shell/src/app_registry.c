#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "nomi/app_shell.h"
#include "nomi/config_internal.h"

#define APP_ACTION_ID_MAX_LEN 32u

static bool app_id_valid(const char *id)
{
    if (id == NULL) {
        return false;
    }
    size_t len = strlen(id);
    if (len == 0 || len > APP_ID_MAX_LEN || id[0] < 'a' || id[0] > 'z') {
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

static bool action_id_valid(const char *id)
{
    if (id == NULL) {
        return false;
    }
    size_t len = strlen(id);
    if (len == 0 || len > APP_ACTION_ID_MAX_LEN || id[0] < 'a' || id[0] > 'z') {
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

static bool utf8_text_valid(const char *text, size_t max_bytes)
{
    if (text == NULL) {
        return false;
    }
    size_t len = strlen(text);
    if (len == 0 || len > max_bytes) {
        return false;
    }
    size_t i = 0;
    while (i < len) {
        unsigned char c = (unsigned char)text[i];
        size_t extra;
        uint32_t codepoint;
        if (c < 0x80) {
            codepoint = c;
            extra = 0;
        } else if ((c & 0xE0) == 0xC0) {
            codepoint = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            codepoint = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            codepoint = c & 0x07;
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= len) {
            return false;
        }
        for (size_t j = 1; j <= extra; ++j) {
            unsigned char next = (unsigned char)text[i + j];
            if ((next & 0xC0) != 0x80) {
                return false;
            }
            codepoint = (codepoint << 6) | (next & 0x3F);
        }
        if ((extra == 1 && codepoint < 0x80)
            || (extra == 2 && codepoint < 0x800)
            || (extra == 3 && codepoint < 0x10000)) {
            return false;
        }
        if (codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
            return false;
        }
        i += extra + 1;
    }
    return true;
}

static bool semver_component_valid(const char *text, size_t len)
{
    if (len == 0 || (len > 1 && text[0] == '0')) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
    }
    return true;
}

static bool semver_valid(const char *version)
{
    if (version == NULL) {
        return false;
    }
    const char *cursor = version;
    for (size_t part = 0; part < 3; ++part) {
        const char *dot = strchr(cursor, '.');
        size_t len = dot == NULL ? strlen(cursor) : (size_t)(dot - cursor);
        if (!semver_component_valid(cursor, len)) {
            return false;
        }
        if (dot == NULL) {
            return part == 2;
        }
        cursor = dot + 1;
    }
    return false;
}

static bool descriptor_valid(const app_descriptor_t *descriptor)
{
    if (descriptor == NULL || descriptor->sdk_version != APP_SDK_VERSION) {
        return false;
    }
    if (!app_id_valid(descriptor->id) || !semver_valid(descriptor->version)) {
        return false;
    }
    if (!utf8_text_valid(descriptor->name_zh, 96)
        || !utf8_text_valid(descriptor->name_en, 96)) {
        return false;
    }
    if (descriptor->icon != NULL && descriptor->icon[0] == '\0') {
        return false;
    }
    if (descriptor->settings_version < 1
        || descriptor->settings_count > APP_SETTINGS_MAX
        || (descriptor->settings_count > 0 && descriptor->settings == NULL)) {
        return false;
    }
    if (core_config_validate_settings(descriptor->settings,
                                      descriptor->settings_count,
                                      APP_SETTINGS_MAX, true) != ESP_OK) {
        return false;
    }
    if (descriptor->actions_count > APP_ACTIONS_MAX
        || (descriptor->actions_count > 0 && descriptor->actions == NULL)) {
        return false;
    }
    for (size_t i = 0; i < descriptor->actions_count; ++i) {
        const app_action_desc_t *action = &descriptor->actions[i];
        if (!action_id_valid(action->id) || action->handler == NULL
            || action->title_zh == NULL || action->title_zh[0] == '\0'
            || action->title_en == NULL || action->title_en[0] == '\0') {
            return false;
        }
        for (size_t j = 0; j < i; ++j) {
            if (strcmp(descriptor->actions[j].id, action->id) == 0) {
                return false;
            }
        }
    }
    return descriptor->activate != NULL && descriptor->deactivate != NULL;
}

static const app_descriptor_t **g_registry;
static size_t g_registry_count;

esp_err_t app_registry_reset(const app_descriptor_t *const *descriptors,
                             size_t count)
{
    if (count > 0 && descriptors == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    const app_descriptor_t **next = NULL;
    if (count > 0) {
        next = calloc(count, sizeof *next);
        if (next == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    size_t accepted = 0;
    for (size_t i = 0; i < count; ++i) {
        const app_descriptor_t *descriptor = descriptors[i];
        if (!descriptor_valid(descriptor)) {
            continue;
        }
        bool duplicate = false;
        for (size_t j = 0; j < accepted; ++j) {
            if (strcmp(next[j]->id, descriptor->id) == 0) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            continue;
        }
        next[accepted] = descriptor;
        accepted += 1;
    }
    free(g_registry);
    g_registry = next;
    g_registry_count = accepted;
    return ESP_OK;
}

size_t app_registry_count(void)
{
    return g_registry_count;
}

const app_descriptor_t *app_registry_get(size_t index)
{
    if (index >= g_registry_count) {
        return NULL;
    }
    return g_registry[index];
}
