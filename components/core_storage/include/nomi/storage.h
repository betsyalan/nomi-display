#ifndef NOMI_STORAGE_H
#define NOMI_STORAGE_H

#include <stddef.h>

#include "nomi/errors.h"

typedef enum {
    CORE_STORAGE_AREA_STATE = 0, /* /data/apps/<app_id>/state/ */
    CORE_STORAGE_AREA_CACHE      /* /data/apps/<app_id>/cache/ */
} core_storage_area_t;

esp_err_t core_storage_read_file(const char *app_id, core_storage_area_t area,
                                 const char *rel_path, void *buf, size_t *inout_len);
esp_err_t core_storage_write_file_atomic(const char *app_id, core_storage_area_t area,
                                         const char *rel_path, const void *data, size_t len);
esp_err_t core_storage_delete_file(const char *app_id, core_storage_area_t area,
                                   const char *rel_path);

#endif
