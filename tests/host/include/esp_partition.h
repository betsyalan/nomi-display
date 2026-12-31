#ifndef NOMI_HOST_ESP_PARTITION_H
#define NOMI_HOST_ESP_PARTITION_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    uint32_t size;
} esp_partition_t;

typedef enum {
    ESP_PARTITION_TYPE_DATA = 0,
} esp_partition_type_t;

typedef enum {
    ESP_PARTITION_SUBTYPE_DATA_FAT = 0,
} esp_partition_subtype_t;

const esp_partition_t *esp_partition_find_first(esp_partition_type_t type,
                                                esp_partition_subtype_t subtype,
                                                const char *label);
esp_err_t esp_partition_read(const esp_partition_t *partition, size_t src_offset,
                             void *dst, size_t size);

#endif
