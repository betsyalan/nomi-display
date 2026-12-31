#ifndef APP_SDK_H
#define APP_SDK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/config.h"
#include "nomi/errors.h"
#include "nomi/storage.h"
#include "nomi/time.h"
#include "nomi/ui.h"
#include "nomi/weather.h"

#define APP_SDK_VERSION 1u
#define APP_ID_MAX_LEN 24
#define APP_SETTINGS_MAX 32
#define APP_ACTIONS_MAX 8

typedef struct app_ctx app_ctx_t;
typedef struct app_action_ctx app_action_ctx_t;
typedef core_ui_cb_t app_ui_fn_t;

typedef struct app_action_desc {
    const char *id;
    const char *title_zh;
    const char *title_en;
    const char *confirm_zh;
    const char *confirm_en;
    esp_err_t (*handler)(app_action_ctx_t *ctx);
} app_action_desc_t;

typedef struct app_descriptor {
    uint32_t sdk_version;
    const char *id;
    const char *version;
    const char *name_zh;
    const char *name_en;
    const char *icon;
    int default_order;
    bool default_enabled;
    uint32_t settings_version;
    const core_config_setting_t *settings;
    size_t settings_count;
    const app_action_desc_t *actions;
    size_t actions_count;
    esp_err_t (*activate)(app_ctx_t *ctx);
    void (*deactivate)(app_ctx_t *ctx);
    void (*on_config)(app_ctx_t *ctx);
} app_descriptor_t;

/*
 * app_ctx_t is created by the App Shell for one activation and is valid until
 * that activation's deactivate returns. APP code must not retain it.
 *
 * app_ctx_root, app_post_ui and app_weather_* are added when core_ui and
 * core_weather exist; this slice intentionally exposes only the available
 * config/storage context surface.
 */
const char *app_ctx_app_id(const app_ctx_t *ctx);
lv_obj_t *app_ctx_root(const app_ctx_t *ctx);

esp_err_t app_config_get_bool(const app_ctx_t *ctx, const char *key, bool *out);
esp_err_t app_config_get_int(const app_ctx_t *ctx, const char *key, int32_t *out);
esp_err_t app_config_get_number(const app_ctx_t *ctx, const char *key, double *out);
esp_err_t app_config_get_string(const app_ctx_t *ctx, const char *key,
                                char *out, size_t *inout_len);
esp_err_t app_config_get_enum(const app_ctx_t *ctx, const char *key,
                              char *out, size_t *inout_len);

esp_err_t app_storage_read(const app_ctx_t *ctx, core_storage_area_t area,
                           const char *rel_path, void *buf, size_t *len);
esp_err_t app_storage_write(const app_ctx_t *ctx, core_storage_area_t area,
                            const char *rel_path, const void *data, size_t len);
esp_err_t app_storage_delete(const app_ctx_t *ctx, core_storage_area_t area,
                             const char *rel_path);
esp_err_t app_post_ui(app_ctx_t *ctx, app_ui_fn_t fn, void *arg);
esp_err_t app_weather_subscribe(app_ctx_t *ctx, core_weather_cb_t cb,
                                void *user_ctx, core_weather_sub_t *sub);
esp_err_t app_weather_unsubscribe(core_weather_sub_t *sub);

#endif
