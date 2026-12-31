#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "fake_nvs_backend.h"

static fake_nvs_entry_t *find_entry(fake_nvs_backend_t *fake, const char *name,
                                    const char *key)
{
    for (size_t i = 0; i < FAKE_NVS_MAX_BLOBS; ++i) {
        fake_nvs_entry_t *entry = &fake->entries[i];
        if (entry->used && strcmp(entry->name, name) == 0
            && strcmp(entry->key, key) == 0) {
            return entry;
        }
    }
    return NULL;
}

static fake_nvs_entry_t *allocate_entry(fake_nvs_backend_t *fake, const char *name,
                                        const char *key)
{
    fake_nvs_entry_t *free_entry = NULL;
    for (size_t i = 0; i < FAKE_NVS_MAX_BLOBS; ++i) {
        fake_nvs_entry_t *entry = &fake->entries[i];
        if (entry->used && strcmp(entry->name, name) == 0
            && strcmp(entry->key, key) == 0) {
            return entry;
        }
        if (!entry->used && free_entry == NULL) {
            free_entry = entry;
        }
    }
    return free_entry;
}

static bool valid_name_key(const char *name, const char *key)
{
    return name != NULL && key != NULL && name[0] != '\0' && key[0] != '\0'
           && strlen(name) <= FAKE_NVS_NAME_MAX && strlen(key) <= FAKE_NVS_KEY_MAX;
}

static esp_err_t fake_get_blob(void *ctx, const char *name, const char *key,
                               void *out, size_t *inout_len)
{
    fake_nvs_backend_t *fake = ctx;
    fake->get_calls += 1;
    if (fake->fail_get != ESP_OK) {
        return fake->fail_get;
    }
    if (!valid_name_key(name, key) || out == NULL || inout_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    fake_nvs_entry_t *entry = find_entry(fake, name, key);
    if (entry == NULL) {
        return ESP_ERR_NOMI_NOT_FOUND;
    }
    if (*inout_len < entry->len) {
        *inout_len = entry->len;
        return ESP_ERR_NOMI_BUFFER_TOO_SMALL;
    }
    if (entry->len > 0) {
        memcpy(out, entry->data, entry->len);
    }
    *inout_len = entry->len;
    return ESP_OK;
}

static esp_err_t fake_set_blob(void *ctx, const char *name, const char *key,
                               const void *data, size_t len)
{
    fake_nvs_backend_t *fake = ctx;
    fake->set_calls += 1;
    if (fake->fail_set != ESP_OK) {
        return fake->fail_set;
    }
    if (!valid_name_key(name, key) || data == NULL || len == 0
        || len > CORE_STORAGE_NVS_BLOB_MAX) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    fake_nvs_entry_t *entry = allocate_entry(fake, name, key);
    if (entry == NULL) {
        return ESP_ERR_NOMI_STORAGE_FULL;
    }
    memset(entry, 0, sizeof *entry);
    entry->used = true;
    memcpy(entry->name, name, strlen(name) + 1);
    memcpy(entry->key, key, strlen(key) + 1);
    entry->len = len;
    memcpy(entry->data, data, len);
    return ESP_OK;
}

static esp_err_t fake_erase_key(void *ctx, const char *name, const char *key)
{
    fake_nvs_backend_t *fake = ctx;
    fake->erase_calls += 1;
    if (fake->fail_erase != ESP_OK) {
        return fake->fail_erase;
    }
    if (!valid_name_key(name, key)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    fake_nvs_entry_t *entry = find_entry(fake, name, key);
    if (entry != NULL) {
        memset(entry, 0, sizeof *entry);
    }
    return ESP_OK;
}

static esp_err_t fake_commit(void *ctx)
{
    fake_nvs_backend_t *fake = ctx;
    fake->commit_calls += 1;
    return fake->fail_commit;
}

void fake_nvs_init(fake_nvs_backend_t *fake)
{
    memset(fake, 0, sizeof *fake);
    fake->backend.ctx = fake;
    fake->backend.get_blob = fake_get_blob;
    fake->backend.set_blob = fake_set_blob;
    fake->backend.erase_key = fake_erase_key;
    fake->backend.commit = fake_commit;
}

bool fake_nvs_seed(fake_nvs_backend_t *fake, const char *name, const char *key,
                   const void *data, size_t len)
{
    if (!valid_name_key(name, key) || data == NULL || len == 0
        || len > CORE_STORAGE_NVS_BLOB_MAX) {
        return false;
    }
    fake_nvs_entry_t *entry = allocate_entry(fake, name, key);
    if (entry == NULL) {
        return false;
    }
    memset(entry, 0, sizeof *entry);
    entry->used = true;
    memcpy(entry->name, name, strlen(name) + 1);
    memcpy(entry->key, key, strlen(key) + 1);
    entry->len = len;
    memcpy(entry->data, data, len);
    return true;
}

bool fake_nvs_read(fake_nvs_backend_t *fake, const char *name, const char *key,
                   uint8_t *out, size_t *inout_len)
{
    if (!valid_name_key(name, key) || out == NULL || inout_len == NULL) {
        return false;
    }
    fake_nvs_entry_t *entry = find_entry(fake, name, key);
    if (entry == NULL || *inout_len < entry->len) {
        return false;
    }
    if (entry->len > 0) {
        memcpy(out, entry->data, entry->len);
    }
    *inout_len = entry->len;
    return true;
}

bool fake_nvs_equal(fake_nvs_backend_t *fake, const char *name, const char *key,
                    const void *data, size_t len)
{
    if (!valid_name_key(name, key) || data == NULL) {
        return false;
    }
    fake_nvs_entry_t *entry = find_entry(fake, name, key);
    return entry != NULL && entry->len == len
           && (len == 0 || memcmp(entry->data, data, len) == 0);
}

bool fake_nvs_absent(fake_nvs_backend_t *fake, const char *name, const char *key)
{
    if (!valid_name_key(name, key)) {
        return false;
    }
    return find_entry(fake, name, key) == NULL;
}
