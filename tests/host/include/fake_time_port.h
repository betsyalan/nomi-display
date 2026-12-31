#ifndef FAKE_TIME_PORT_H
#define FAKE_TIME_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/time_internal.h"

typedef struct {
    core_time_port_t port;
    int request_calls;
    esp_err_t request_result;
    uint64_t now_ms;
    int lock_depth;
    int lock_calls;
    int unlock_calls;
    bool request_called_under_lock;
} fake_time_port_t;

void fake_time_port_init(fake_time_port_t *fake);
void fake_time_port_advance(fake_time_port_t *fake, uint64_t delta_ms);

#endif
