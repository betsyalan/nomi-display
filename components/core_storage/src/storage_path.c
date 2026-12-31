#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "nomi/storage_internal.h"

static bool allowed_segment_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
           || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

static bool allowed_app_id_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static const char *area_name(core_storage_area_t area)
{
    switch (area) {
    case CORE_STORAGE_AREA_STATE:
        return "state";
    case CORE_STORAGE_AREA_CACHE:
        return "cache";
    default:
        return NULL;
    }
}

bool core_storage_app_id_valid(const char *app_id)
{
    if (app_id == NULL) {
        return false;
    }
    size_t len = strlen(app_id);
    if (len < 1 || len > 24 || app_id[0] < 'a' || app_id[0] > 'z') {
        return false;
    }
    for (size_t i = 1; i < len; ++i) {
        if (!allowed_app_id_char(app_id[i])) {
            return false;
        }
    }
    return true;
}

bool core_storage_rel_path_valid(const char *rel_path)
{
    if (rel_path == NULL || rel_path[0] == '\0') {
        return false;
    }
    size_t len = strlen(rel_path);
    if (len > 160) {
        return false;
    }
    size_t segments = 0;
    size_t i = 0;
    while (i < len) {
        if (rel_path[i] == '/' || segments >= 4) {
            return false;
        }
        size_t start = i;
        while (i < len && rel_path[i] != '/') {
            if (!allowed_segment_char(rel_path[i])) {
                return false;
            }
            ++i;
        }
        size_t segment_len = i - start;
        if (segment_len < 1 || segment_len > 64) {
            return false;
        }
        if ((segment_len == 1 && rel_path[start] == '.')
            || (segment_len == 2 && rel_path[start] == '.'
                && rel_path[start + 1] == '.')
            || (segment_len == 11
                && memcmp(rel_path + start, "config.json", 11) == 0)) {
            return false;
        }
        ++segments;
        if (i < len) {
            ++i;
            if (i == len) {
                return false;
            }
        }
    }
    return segments > 0;
}

esp_err_t core_storage_build_area_path(const char *app_id, core_storage_area_t area,
                                       char *out, size_t out_size)
{
    const char *name = area_name(area);
    if (!core_storage_app_id_valid(app_id) || name == NULL || out == NULL
        || out_size == 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    int required = snprintf(NULL, 0, "/data/apps/%s/%s", app_id, name);
    if (required < 0 || (size_t)required >= out_size) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    (void)snprintf(out, out_size, "/data/apps/%s/%s", app_id, name);
    return ESP_OK;
}

esp_err_t core_storage_build_app_path(const char *app_id, core_storage_area_t area,
                                      const char *rel_path, char *out, size_t out_size)
{
    const char *name = area_name(area);
    if (!core_storage_app_id_valid(app_id) || name == NULL
        || !core_storage_rel_path_valid(rel_path) || out == NULL || out_size == 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    int required = snprintf(NULL, 0, "/data/apps/%s/%s/%s", app_id, name, rel_path);
    if (required < 0 || (size_t)required >= out_size) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    (void)snprintf(out, out_size, "/data/apps/%s/%s/%s", app_id, name, rel_path);
    return ESP_OK;
}

esp_err_t core_storage_build_app_config_path(const char *app_id, char *out,
                                             size_t out_size)
{
    if (!core_storage_app_id_valid(app_id) || out == NULL || out_size == 0) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    int required = snprintf(NULL, 0, "/data/apps/%s/config.json", app_id);
    if (required < 0 || (size_t)required >= out_size) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    (void)snprintf(out, out_size, "/data/apps/%s/config.json", app_id);
    return ESP_OK;
}
