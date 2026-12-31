#include "nomi/weather.h"

esp_err_t core_weather_subscribe(core_ui_scope_t *scope, core_weather_cb_t cb,
                                 void *user_ctx, core_weather_sub_t *sub)
{
    (void)scope;
    (void)cb;
    (void)user_ctx;
    (void)sub;
    return ESP_ERR_NOMI_NOT_READY;
}

esp_err_t core_weather_unsubscribe(core_weather_sub_t *sub)
{
    (void)sub;
    return ESP_ERR_NOMI_NOT_READY;
}
