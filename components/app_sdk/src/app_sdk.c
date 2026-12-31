#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_sdk.h"
#include "nomi/app_ctx_internal.h"
#include "nomi/config.h"
#include "nomi/storage.h"

static bool ctx_valid(const app_ctx_t *ctx)
{
    return ctx != NULL && ctx->app_id != NULL;
}

const char *app_ctx_app_id(const app_ctx_t *ctx)
{
    return ctx == NULL ? NULL : ctx->app_id;
}

lv_obj_t *app_ctx_root(const app_ctx_t *ctx)
{
    if (!ctx_valid(ctx) || ctx->root == NULL) {
        return NULL;
    }
    return ctx->root;
}

esp_err_t app_config_get_bool(const app_ctx_t *ctx, const char *key, bool *out)
{
    if (!ctx_valid(ctx) || key == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_config_get_app_bool(ctx->app_id, key, out);
}

esp_err_t app_config_get_int(const app_ctx_t *ctx, const char *key, int32_t *out)
{
    if (!ctx_valid(ctx) || key == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_config_get_app_int(ctx->app_id, key, out);
}

esp_err_t app_config_get_number(const app_ctx_t *ctx, const char *key, double *out)
{
    if (!ctx_valid(ctx) || key == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_config_get_app_number(ctx->app_id, key, out);
}

esp_err_t app_config_get_string(const app_ctx_t *ctx, const char *key,
                                char *out, size_t *inout_len)
{
    if (!ctx_valid(ctx) || key == NULL || out == NULL || inout_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_config_get_app_string(ctx->app_id, key, out, inout_len);
}

esp_err_t app_config_get_enum(const app_ctx_t *ctx, const char *key,
                              char *out, size_t *inout_len)
{
    if (!ctx_valid(ctx) || key == NULL || out == NULL || inout_len == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_config_get_app_enum(ctx->app_id, key, out, inout_len);
}

esp_err_t app_storage_read(const app_ctx_t *ctx, core_storage_area_t area,
                           const char *rel_path, void *buf, size_t *len)
{
    if (!ctx_valid(ctx)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_storage_read_file(ctx->app_id, area, rel_path, buf, len);
}

esp_err_t app_storage_write(const app_ctx_t *ctx, core_storage_area_t area,
                            const char *rel_path, const void *data, size_t len)
{
    if (!ctx_valid(ctx)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_storage_write_file_atomic(ctx->app_id, area, rel_path, data, len);
}

esp_err_t app_storage_delete(const app_ctx_t *ctx, core_storage_area_t area,
                             const char *rel_path)
{
    if (!ctx_valid(ctx)) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_storage_delete_file(ctx->app_id, area, rel_path);
}

esp_err_t app_post_ui(app_ctx_t *ctx, app_ui_fn_t fn, void *arg)
{
    if (!ctx_valid(ctx) || ctx->scope == NULL || fn == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_ui_scope_post(ctx->scope, fn, arg);
}

esp_err_t app_weather_subscribe(app_ctx_t *ctx, core_weather_cb_t cb,
                                void *user_ctx, core_weather_sub_t *sub)
{
    if (!ctx_valid(ctx) || ctx->scope == NULL || cb == NULL || sub == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_weather_subscribe(ctx->scope, cb, user_ctx, sub);
}

esp_err_t app_weather_unsubscribe(core_weather_sub_t *sub)
{
    if (sub == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    return core_weather_unsubscribe(sub);
}
