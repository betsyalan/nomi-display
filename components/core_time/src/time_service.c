#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nomi/time_internal.h"
#include "nomi/time_lunar.h"

typedef struct {
    core_time_port_t port;
    bool initialized;
    bool valid;
    bool synced;
    bool in_flight;
    bool has_attempt;
    core_time_sync_state_t last_sync_state;
    int64_t last_sync_epoch;
    int64_t last_sync_attempt_epoch;
    esp_err_t last_error;
    int64_t epoch_base;
    uint64_t base_ms;
    uint64_t last_attempt_ms;
    int32_t offset_sec;
} core_time_service_t;

static core_time_service_t s_service;

static int64_t epoch_at_locked(uint64_t now_ms)
{
    if (!s_service.valid) {
        return 0;
    }
    uint64_t elapsed = now_ms >= s_service.base_ms
                           ? now_ms - s_service.base_ms
                           : 0;
    return s_service.epoch_base + (int64_t)(elapsed / 1000u);
}

esp_err_t core_time_service_init(const core_time_port_t *port)
{
    if (port == NULL || port->request_sync == NULL || port->lock == NULL
        || port->unlock == NULL || port->now_ms == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (s_service.initialized) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    memset(&s_service, 0, sizeof s_service);
    s_service.port = *port;
    s_service.offset_sec = 28800;
    s_service.initialized = true;
    return ESP_OK;
}

void core_time_service_shutdown(void)
{
    if (s_service.initialized) {
        s_service.port.lock(s_service.port.ctx);
        s_service.initialized = false;
        s_service.port.unlock(s_service.port.ctx);
    }
    memset(&s_service, 0, sizeof s_service);
}

void core_time_service_set_timezone(const char *timezone)
{
    if (!s_service.initialized) {
        return;
    }
    int32_t offset = 28800;
    if (timezone == NULL || !core_time_tz_lookup(timezone, &offset, NULL)) {
        offset = 28800;
    }
    s_service.port.lock(s_service.port.ctx);
    s_service.offset_sec = offset;
    s_service.port.unlock(s_service.port.ctx);
}

void core_time_service_set_initial_epoch(int64_t epoch, bool valid)
{
    if (!s_service.initialized) {
        return;
    }
    uint64_t now_ms = s_service.port.now_ms(s_service.port.ctx);
    s_service.port.lock(s_service.port.ctx);
    if (valid && epoch >= CORE_TIME_VALID_EPOCH_MIN) {
        s_service.valid = true;
        s_service.synced = false;
        s_service.epoch_base = epoch;
        s_service.base_ms = now_ms;
    } else {
        s_service.valid = false;
        s_service.synced = false;
        s_service.epoch_base = 0;
        s_service.base_ms = now_ms;
    }
    s_service.port.unlock(s_service.port.ctx);
}

void core_time_service_on_sync_result(bool success, int64_t epoch,
                                      esp_err_t error)
{
    if (!s_service.initialized) {
        return;
    }
    uint64_t now_ms = s_service.port.now_ms(s_service.port.ctx);
    s_service.port.lock(s_service.port.ctx);
    s_service.in_flight = false;
    if (success && epoch >= CORE_TIME_VALID_EPOCH_MIN) {
        s_service.valid = true;
        s_service.synced = true;
        s_service.last_sync_state = CORE_TIME_SYNC_OK;
        s_service.last_sync_epoch = epoch;
        s_service.last_error = ESP_OK;
        s_service.epoch_base = epoch;
        s_service.base_ms = now_ms;
    } else {
        s_service.synced = false;
        s_service.last_sync_state = CORE_TIME_SYNC_FAILED;
        if (error != ESP_OK) {
            s_service.last_error = error;
        } else if (success) {
            s_service.last_error = ESP_ERR_NOMI_VALIDATION;
        } else {
            s_service.last_error = ESP_ERR_NOMI_TIMEOUT;
        }
    }
    s_service.port.unlock(s_service.port.ctx);
}

esp_err_t core_time_get_local(core_time_local_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_service.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_service.port.lock(s_service.port.ctx);
    if (!s_service.initialized) {
        s_service.port.unlock(s_service.port.ctx);
        return ESP_ERR_NOMI_NOT_READY;
    }
    bool valid = s_service.valid;
    bool synced = s_service.synced;
    int32_t offset = s_service.offset_sec;
    uint64_t now_ms = s_service.port.now_ms(s_service.port.ctx);
    int64_t epoch = valid ? epoch_at_locked(now_ms) : 0;
    s_service.port.unlock(s_service.port.ctx);

    memset(out, 0, sizeof *out);
    out->utc_offset_sec = offset;
    if (valid) {
        core_time_calc_from_epoch(epoch, offset, out);
        out->valid = true;
        out->synced = synced;
    }
    return ESP_OK;
}

esp_err_t core_time_get_status(core_time_status_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_service.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_service.port.lock(s_service.port.ctx);
    if (!s_service.initialized) {
        s_service.port.unlock(s_service.port.ctx);
        return ESP_ERR_NOMI_NOT_READY;
    }
    memset(out, 0, sizeof *out);
    out->time_valid = s_service.valid;
    out->synced = s_service.synced;
    out->last_sync_state = s_service.last_sync_state;
    out->last_sync_epoch = s_service.last_sync_epoch;
    out->last_sync_attempt_epoch = s_service.last_sync_attempt_epoch;
    out->last_error = s_service.last_error;
    s_service.port.unlock(s_service.port.ctx);
    return ESP_OK;
}

esp_err_t core_time_get_lunar(const core_time_local_t *local, core_lunar_t *out)
{
    if (local == NULL || out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_service.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    return core_time_lunar_convert(local, out);
}

esp_err_t core_time_request_sync(void)
{
    if (!s_service.initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_service.port.lock(s_service.port.ctx);
    if (!s_service.initialized) {
        s_service.port.unlock(s_service.port.ctx);
        return ESP_ERR_NOMI_NOT_READY;
    }
    uint64_t now_ms = s_service.port.now_ms(s_service.port.ctx);
    if (s_service.in_flight
        || (s_service.has_attempt
            && now_ms - s_service.last_attempt_ms
                   < CORE_TIME_SYNC_THROTTLE_MS)) {
        s_service.port.unlock(s_service.port.ctx);
        return ESP_ERR_NOMI_BUSY;
    }
    s_service.in_flight = true;
    s_service.has_attempt = true;
    s_service.last_attempt_ms = now_ms;
    s_service.last_sync_attempt_epoch = epoch_at_locked(now_ms);
    esp_err_t (*request_sync)(void *) = s_service.port.request_sync;
    void *ctx = s_service.port.ctx;
    s_service.port.unlock(s_service.port.ctx);

    esp_err_t error = request_sync(ctx);
    if (error != ESP_OK) {
        s_service.port.lock(s_service.port.ctx);
        s_service.in_flight = false;
        s_service.last_sync_state = CORE_TIME_SYNC_FAILED;
        s_service.last_error = error;
        s_service.port.unlock(s_service.port.ctx);
    }
    return error;
}
