#ifndef NOMI_MAIN_APP_REGISTRY_H
#define NOMI_MAIN_APP_REGISTRY_H

#include <stdbool.h>
#include <stddef.h>

#include "app_sdk.h"

extern const app_descriptor_t *const g_app_registry[];
extern const size_t g_app_registry_count;

bool app_registry_contains(const char *app_id);

#endif
