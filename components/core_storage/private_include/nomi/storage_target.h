#ifndef NOMI_STORAGE_TARGET_H
#define NOMI_STORAGE_TARGET_H

#include "nomi/storage_internal.h"

esp_err_t core_storage_target_nvs_init(void);
const core_storage_nvs_backend_t *core_storage_target_nvs_backend(void);
esp_err_t core_storage_target_data_mount(void);
const core_storage_backend_t *core_storage_target_file_backend(void);

#endif
