#ifndef NOMI_HOST_FAKE_NVS_BACKEND_H
#define NOMI_HOST_FAKE_NVS_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/storage_internal.h"

#define FAKE_NVS_MAX_BLOBS 8
#define FAKE_NVS_NAME_MAX 15
#define FAKE_NVS_KEY_MAX 15

typedef struct {
    bool used;
    char name[FAKE_NVS_NAME_MAX + 1];
    char key[FAKE_NVS_KEY_MAX + 1];
    size_t len;
    uint8_t data[CORE_STORAGE_NVS_BLOB_MAX];
} fake_nvs_entry_t;

typedef struct {
    fake_nvs_entry_t entries[FAKE_NVS_MAX_BLOBS];
    size_t get_calls;
    size_t set_calls;
    size_t erase_calls;
    size_t commit_calls;
    esp_err_t fail_get;
    esp_err_t fail_set;
    esp_err_t fail_erase;
    esp_err_t fail_commit;
    core_storage_nvs_backend_t backend;
} fake_nvs_backend_t;

void fake_nvs_init(fake_nvs_backend_t *fake);
bool fake_nvs_seed(fake_nvs_backend_t *fake, const char *name, const char *key,
                   const void *data, size_t len);
bool fake_nvs_read(fake_nvs_backend_t *fake, const char *name, const char *key,
                   uint8_t *out, size_t *inout_len);
bool fake_nvs_equal(fake_nvs_backend_t *fake, const char *name, const char *key,
                    const void *data, size_t len);
bool fake_nvs_absent(fake_nvs_backend_t *fake, const char *name, const char *key);

#endif
