#ifndef NOMI_APP_CTX_INTERNAL_H
#define NOMI_APP_CTX_INTERNAL_H

#include "app_sdk.h"

/* Internal to App Shell/app_sdk; never exposed to APP code. */
struct app_ctx {
    const char *app_id;
    core_ui_scope_t *scope;
    lv_obj_t *root;
};

#endif
