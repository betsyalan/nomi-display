#ifndef NOMI_TIME_SYNC_GATE_H
#define NOMI_TIME_SYNC_GATE_H

#include <stdbool.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef struct {
    void *ctx;
    void (*lock)(void *ctx);
    void (*unlock)(void *ctx);
    void (*commit)(bool success, int64_t epoch, esp_err_t error, void *ctx);
} time_sync_gate_port_t;

typedef enum {
    TIME_SYNC_GATE_OK = 0,
    TIME_SYNC_GATE_BUSY,
    TIME_SYNC_GATE_UNAVAILABLE,
} time_sync_gate_result_t;

typedef struct {
    time_sync_gate_port_t port;
    bool network_ready;
    bool sntp_initialized;
    bool sntp_initializing;
    bool waiting;
    uint32_t request_seq;
    uint32_t active_seq;
} time_sync_gate_t;

void time_sync_gate_init(time_sync_gate_t *gate,
                         const time_sync_gate_port_t *port);
time_sync_gate_result_t time_sync_gate_begin_request(time_sync_gate_t *gate,
                                                     uint32_t *seq);
void time_sync_gate_cancel_request(time_sync_gate_t *gate, uint32_t seq);
bool time_sync_gate_on_timeout(time_sync_gate_t *gate);
bool time_sync_gate_on_success(time_sync_gate_t *gate, int64_t epoch);
bool time_sync_gate_set_network_ready(time_sync_gate_t *gate, bool ready);
void time_sync_gate_mark_sntp_initialized(time_sync_gate_t *gate);
bool time_sync_gate_is_network_ready(time_sync_gate_t *gate);

#endif
