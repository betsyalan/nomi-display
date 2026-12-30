#ifndef NOMI_HOST_FAKE_STORAGE_BACKEND_H
#define NOMI_HOST_FAKE_STORAGE_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/storage_internal.h"

#define FAKE_STORAGE_MAX_FILES 72
#define FAKE_STORAGE_PATH_MAX CORE_STORAGE_MANAGED_PATH_MAX
#define FAKE_STORAGE_DATA_MAX 65536
#define FAKE_STORAGE_MAX_FAULTS 4

typedef enum {
    FAKE_STORAGE_OP_FILE_SIZE = 1,
    FAKE_STORAGE_OP_READ,
    FAKE_STORAGE_OP_WRITE,
    FAKE_STORAGE_OP_REMOVE,
    FAKE_STORAGE_OP_RENAME,
    FAKE_STORAGE_OP_DIR_STATS,
    FAKE_STORAGE_OP_ENSURE_DIR,
    FAKE_STORAGE_OP_FREE_SPACE
} fake_storage_op_t;

typedef struct {
    bool used;
    char path[FAKE_STORAGE_PATH_MAX];
    size_t size;
    uint8_t data[FAKE_STORAGE_DATA_MAX];
} fake_storage_file_t;

typedef struct {
    bool used;
    fake_storage_op_t op;
    char path[FAKE_STORAGE_PATH_MAX];
    esp_err_t error;
    int skip;
} fake_storage_fault_t;

typedef struct {
    fake_storage_file_t files[FAKE_STORAGE_MAX_FILES];
    fake_storage_fault_t faults[FAKE_STORAGE_MAX_FAULTS];
    core_storage_backend_t backend;
    bool corrupt_next_write;
    bool truncate_next_write;
    size_t truncate_to;
    bool short_read_next;
    size_t free_space_bytes;
    bool had_ensure_dir;
    char last_ensured_path[FAKE_STORAGE_PATH_MAX];
} fake_storage_backend_t;

void fake_storage_init(fake_storage_backend_t *fake);
bool fake_storage_seed(fake_storage_backend_t *fake, const char *path,
                       const void *data, size_t len);
fake_storage_file_t *fake_storage_find(fake_storage_backend_t *fake, const char *path);
bool fake_storage_equal(fake_storage_backend_t *fake, const char *path,
                        const void *data, size_t len);
bool fake_storage_absent(fake_storage_backend_t *fake, const char *path);
bool fake_storage_fail(fake_storage_backend_t *fake, fake_storage_op_t op,
                       const char *path, esp_err_t error, int skip);
void fake_storage_corrupt_next_write(fake_storage_backend_t *fake);
void fake_storage_truncate_next_write(fake_storage_backend_t *fake, size_t len);
void fake_storage_short_read_next(fake_storage_backend_t *fake);
void fake_storage_set_free_space(fake_storage_backend_t *fake, size_t free_bytes);

#endif
