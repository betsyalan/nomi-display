#include <stdbool.h>
#include <stdint.h>
#include <sys/time.h>
#include <time.h>

#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "nomi/config.h"
#include "nomi/time_config.h"
#include "nomi/time_internal.h"
#include "nomi/time_target.h"

#define TIME_TAG "nomi.time"
#define SNTP_SYNC_INTERVAL_MS (6u * 60u * 60u * 1000u)
#define SNTP_TIMEOUT_US (30ULL * 1000ULL * 1000ULL)

static portMUX_TYPE s_state_lock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_handle_lock = portMUX_INITIALIZER_UNLOCKED;
static esp_timer_handle_t s_timeout_timer;
static esp_timer_handle_t s_sync_retry_timer;
static bool s_waiting;
static bool s_started;
static bool s_sntp_initialized;
static bool s_network_ready;
static uint32_t s_request_seq;
static uint32_t s_active_seq;

static uint64_t target_now_ms(void *ctx)
{
    (void)ctx;
    return (uint64_t)(esp_timer_get_time() / 1000);
}

static void target_lock(void *ctx)
{
    (void)ctx;
    portENTER_CRITICAL(&s_state_lock);
}

static void target_unlock(void *ctx)
{
    (void)ctx;
    portEXIT_CRITICAL(&s_state_lock);
}

static void sntp_timeout_cb(void *arg)
{
    (void)arg;
    bool waiting = false;
    portENTER_CRITICAL(&s_handle_lock);
    if (s_waiting && s_active_seq != 0) {
        s_waiting = false;
        s_active_seq = 0;
        waiting = true;
    }
    portEXIT_CRITICAL(&s_handle_lock);
    if (waiting) {
        ESP_LOGW(TIME_TAG, "SNTP sync timeout");
        core_time_service_on_sync_result(false, 0, ESP_ERR_NOMI_TIMEOUT);
    }
}

static void sntp_sync_cb(struct timeval *tv)
{
    bool apply = false;
    portENTER_CRITICAL(&s_handle_lock);
    s_waiting = false;
    s_active_seq = 0;
    apply = s_network_ready;
    portEXIT_CRITICAL(&s_handle_lock);
    if (s_timeout_timer != NULL) {
        (void)esp_timer_stop(s_timeout_timer);
    }
    if (s_sync_retry_timer != NULL) {
        (void)esp_timer_stop(s_sync_retry_timer);
    }
    if (!apply) {
        return;
    }
    int64_t epoch = tv != NULL ? (int64_t)tv->tv_sec : (int64_t)time(NULL);
    ESP_LOGI(TIME_TAG, "SNTP sync ok epoch=%lld", (long long)epoch);
    core_time_service_on_sync_result(true, epoch, ESP_OK);
}

static void sntp_retry_cb(void *arg)
{
    (void)arg;
    if (!s_network_ready) {
        return;
    }
    esp_err_t error = core_time_request_sync();
    if (error == ESP_ERR_NOMI_BUSY && s_sync_retry_timer != NULL) {
        (void)esp_timer_start_once(s_sync_retry_timer, 5ULL * 1000ULL * 1000ULL);
    }
}

static esp_err_t target_request_sync(void *ctx)
{
    (void)ctx;
    if (s_timeout_timer == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    portENTER_CRITICAL(&s_handle_lock);
    if (!s_network_ready || !s_sntp_initialized) {
        portEXIT_CRITICAL(&s_handle_lock);
        return ESP_ERR_NOMI_UNAVAILABLE;
    }
    if (s_waiting) {
        portEXIT_CRITICAL(&s_handle_lock);
        return ESP_ERR_NOMI_BUSY;
    }
    s_waiting = true;
    s_request_seq += 1u;
    if (s_request_seq == 0) {
        s_request_seq = 1u;
    }
    s_active_seq = s_request_seq;
    uint32_t seq = s_active_seq;
    portEXIT_CRITICAL(&s_handle_lock);

    (void)esp_sntp_restart();
    (void)esp_timer_stop(s_timeout_timer);
    esp_err_t error = esp_timer_start_once(s_timeout_timer, SNTP_TIMEOUT_US);
    if (error != ESP_OK) {
        portENTER_CRITICAL(&s_handle_lock);
        if (s_active_seq == seq) {
            s_waiting = false;
            s_active_seq = 0;
        }
        portEXIT_CRITICAL(&s_handle_lock);
    }
    return error;
}

esp_err_t core_time_target_start(void)
{
    if (s_started) {
        return ESP_OK;
    }
    core_time_port_t port = {
        .ctx = NULL,
        .request_sync = target_request_sync,
        .lock = target_lock,
        .unlock = target_unlock,
        .now_ms = target_now_ms,
    };
    esp_err_t error = core_time_service_init(&port);
    if (error != ESP_OK) {
        return error;
    }
    time_t now = time(NULL);
    core_time_service_set_initial_epoch((int64_t)now,
                                        (int64_t)now >= CORE_TIME_VALID_EPOCH_MIN);
    error = core_time_config_bind();
    if (error != ESP_OK) {
        core_time_service_shutdown();
        return error;
    }
    const esp_timer_create_args_t timer_args = {
        .callback = sntp_timeout_cb,
        .arg = NULL,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "nomi_time_sync",
    };
    error = esp_timer_create(&timer_args, &s_timeout_timer);
    if (error != ESP_OK) {
        core_time_config_unbind();
        core_time_service_shutdown();
        s_timeout_timer = NULL;
        return error;
    }
    const esp_timer_create_args_t retry_args = {
        .callback = sntp_retry_cb,
        .arg = NULL,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "nomi_time_retry",
    };
    error = esp_timer_create(&retry_args, &s_sync_retry_timer);
    if (error != ESP_OK) {
        (void)esp_timer_delete(s_timeout_timer);
        s_timeout_timer = NULL;
        core_time_config_unbind();
        core_time_service_shutdown();
        return error;
    }

    char timezone[32] = {0};
    size_t length = sizeof timezone;
    if (core_config_get_core_enum("timezone", timezone, &length) == ESP_OK) {
        ESP_LOGI(TIME_TAG, "timezone=%s", timezone);
    }
    core_time_status_t status = {0};
    if (core_time_get_status(&status) == ESP_OK) {
        ESP_LOGI(TIME_TAG, "started valid=%d synced=%d state=%d",
                 (int)status.time_valid, (int)status.synced,
                 (int)status.last_sync_state);
    }
    s_started = true;
    ESP_LOGI(TIME_TAG, "SNTP deferred until network ready");
    return ESP_OK;
}

void core_time_target_set_network_ready(bool ready)
{
    if (!s_started) {
        return;
    }
    if (!ready) {
        portENTER_CRITICAL(&s_handle_lock);
        s_network_ready = false;
        s_waiting = false;
        s_active_seq = 0;
        portEXIT_CRITICAL(&s_handle_lock);
        if (s_timeout_timer != NULL) {
            (void)esp_timer_stop(s_timeout_timer);
        }
        if (s_sync_retry_timer != NULL) {
            (void)esp_timer_stop(s_sync_retry_timer);
        }
        core_time_service_on_sync_result(false, 0, ESP_ERR_NOMI_UNAVAILABLE);
        return;
    }
    bool initialize = false;
    portENTER_CRITICAL(&s_handle_lock);
    s_network_ready = true;
    if (!s_sntp_initialized) {
        s_sntp_initialized = true;
        initialize = true;
    }
    portEXIT_CRITICAL(&s_handle_lock);
    if (initialize) {
        esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
        esp_sntp_setservername(0, "pool.ntp.org");
        esp_sntp_set_time_sync_notification_cb(sntp_sync_cb);
        esp_sntp_set_sync_interval(SNTP_SYNC_INTERVAL_MS);
        esp_sntp_init();
    }
    esp_err_t error = core_time_request_sync();
    if (error == ESP_ERR_NOMI_BUSY && s_sync_retry_timer != NULL) {
        (void)esp_timer_stop(s_sync_retry_timer);
        (void)esp_timer_start_once(s_sync_retry_timer, 5ULL * 1000ULL * 1000ULL);
    }
    if (error != ESP_OK && error != ESP_ERR_NOMI_BUSY) {
        ESP_LOGW(TIME_TAG, "network-ready sync request: %s",
                 esp_err_to_name(error));
    }
}
