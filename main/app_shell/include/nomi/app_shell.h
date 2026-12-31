#ifndef NOMI_APP_SHELL_H
#define NOMI_APP_SHELL_H

#include <stdbool.h>
#include <stddef.h>

#include "app_sdk.h"
#include "nomi/errors.h"

/* Internal to main/app_shell and its future UI/control integration. */
typedef struct {
    const app_descriptor_t *const *descriptors;
    size_t descriptor_count;
} app_shell_config_t;

esp_err_t app_registry_reset(const app_descriptor_t *const *descriptors,
                             size_t count);
size_t app_registry_count(void);
const app_descriptor_t *app_registry_get(size_t index);

#endif
