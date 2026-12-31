#ifndef FAKE_WEATHER_PORT_H
#define FAKE_WEATHER_PORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/weather_internal.h"

typedef struct {
    core_weather_port_t port;
    int lock_depth;
    int lock_calls;
    int unlock_calls;
    uint64_t now_ms;
    bool time_valid;
    int64_t now_epoch;
    bool network_ready;
    uint8_t cache_buf[CORE_WEATHER_CACHE_MAX];
    size_t cache_len;
    bool cache_present;
    bool cache_written;
    int cache_write_calls;
    esp_err_t cache_write_result;
    int http_calls;
    char urls[8][513];
    char last_url[513];
    char last_accept[65];
    uint32_t last_timeout_ms;
    esp_err_t http_results[8];
    int http_statuses[8];
    const char *http_bodies[8];
    size_t http_body_lens[8];
    void (*http_hook)(void *arg);
    void *http_hook_arg;
    bool ui_task;
    int post_count;
    struct {
        core_ui_scope_t *scope;
        core_ui_cb_t cb;
        void *arg;
    } posts[32];
    int cleanup_count;
    esp_err_t scope_cancel_result;
    esp_err_t scope_cleanup_remove_result;
    struct {
        core_ui_scope_t *scope;
        weather_scope_cleanup_fn_t fn;
        void *arg;
    } cleanups[8];
} fake_weather_port_t;

void fake_weather_port_init(fake_weather_port_t *fake);
void fake_weather_port_set_http(fake_weather_port_t *fake, int index,
                               const char *body, int status, esp_err_t result);
bool fake_weather_scope_process(fake_weather_port_t *fake);
void fake_weather_scope_destroy(fake_weather_port_t *fake,
                                core_ui_scope_t *scope);

#endif
