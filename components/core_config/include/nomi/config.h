#ifndef NOMI_CONFIG_H
#define NOMI_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef enum {
    CORE_CFG_TYPE_BOOL = 0,
    CORE_CFG_TYPE_INT,
    CORE_CFG_TYPE_NUMBER,
    CORE_CFG_TYPE_STRING,
    CORE_CFG_TYPE_ENUM
} core_cfg_type_t;

typedef struct {
    const char *value;
    const char *label_zh;
    const char *label_en;
} core_cfg_option_t;

typedef struct core_config_setting {
    const char *id;
    core_cfg_type_t type;
    bool has_default;
    bool default_bool;
    int32_t default_int;
    double default_number;
    const char *default_string;

    int32_t min_int, max_int;
    double min_number, max_number;
    uint32_t max_length;

    const core_cfg_option_t *options;
    uint8_t option_count;

    const char *unit;
    const char *label_zh;
    const char *label_en;
    const char *help_zh;
    const char *help_en;
} core_config_setting_t;

typedef struct {
    const char *id;
    bool reset_to_default;
    core_cfg_type_t type;
    bool b;
    int32_t i;
    double n;
    const char *s;
} core_config_value_t;

typedef struct {
    uint32_t generation;
    uint32_t schema_version;
} core_config_patch_result_t;

#endif
