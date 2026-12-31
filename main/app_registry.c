#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "app_registry.h"
#include "smoke_app.h"

const app_descriptor_t *const g_app_registry[] = {&smoke_app, NULL};
const size_t g_app_registry_count =
    sizeof(g_app_registry) / sizeof(g_app_registry[0]) - 1;

bool app_registry_contains(const char *app_id)
{
    if (app_id == NULL) {
        return false;
    }
    for (size_t i = 0; g_app_registry[i] != NULL; ++i) {
        if (strcmp(g_app_registry[i]->id, app_id) == 0) {
            return true;
        }
    }
    return false;
}
