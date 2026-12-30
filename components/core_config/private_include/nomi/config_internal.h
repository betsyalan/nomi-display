#ifndef NOMI_CONFIG_INTERNAL_H
#define NOMI_CONFIG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "nomi/config.h"

esp_err_t core_config_validate_settings(const core_config_setting_t *settings,
                                        size_t count,
                                        size_t max_count,
                                        bool require_defaults);
esp_err_t core_config_validate_value(const core_config_setting_t *settings,
                                     size_t count,
                                     const core_config_value_t *value);

#endif
