#ifndef TODAY_SETTINGS_H
#define TODAY_SETTINGS_H

#include <stddef.h>

#include "nomi/config.h"

#define TODAY_SETTINGS_COUNT 3u

/* Stable schema storage for the static Today descriptor. */
extern const core_config_setting_t today_settings_items[];

const core_config_setting_t *today_settings_schema(size_t *count);

#endif
