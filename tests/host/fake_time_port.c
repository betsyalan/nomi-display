#include <string.h>

#include "fake_time_port.h"

static esp_err_t fake_request_sync(void *ctx)
{
    fake_time_port_t *fake = ctx;
    fake->request_calls += 1;
    fake->request_called_under_lock = fake->lock_depth > 0;
    return fake->request_result;
}

static void fake_lock(void *ctx)
{
    fake_time_port_t *fake = ctx;
    fake->lock_depth += 1;
    fake->lock_calls += 1;
}

static void fake_unlock(void *ctx)
{
    fake_time_port_t *fake = ctx;
    fake->lock_depth -= 1;
    fake->unlock_calls += 1;
}

static uint64_t fake_now_ms(void *ctx)
{
    fake_time_port_t *fake = ctx;
    return fake->now_ms;
}

void fake_time_port_init(fake_time_port_t *fake)
{
    memset(fake, 0, sizeof *fake);
    fake->request_result = ESP_OK;
    fake->port.ctx = fake;
    fake->port.request_sync = fake_request_sync;
    fake->port.lock = fake_lock;
    fake->port.unlock = fake_unlock;
    fake->port.now_ms = fake_now_ms;
}

void fake_time_port_advance(fake_time_port_t *fake, uint64_t delta_ms)
{
    fake->now_ms += delta_ms;
}
