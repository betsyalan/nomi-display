#include <stddef.h>

#include "nomi/time_sync_gate.h"

void time_sync_gate_init(time_sync_gate_t *gate,
                         const time_sync_gate_port_t *port)
{
    if (gate == NULL || port == NULL) {
        return;
    }
    gate->port = *port;
    gate->network_ready = false;
    gate->sntp_initialized = false;
    gate->sntp_initializing = false;
    gate->waiting = false;
    gate->request_seq = 0;
    gate->active_seq = 0;
}

time_sync_gate_result_t time_sync_gate_begin_request(time_sync_gate_t *gate,
                                                     uint32_t *seq)
{
    if (gate == NULL || seq == NULL) {
        return TIME_SYNC_GATE_UNAVAILABLE;
    }
    gate->port.lock(gate->port.ctx);
    if (!gate->network_ready || !gate->sntp_initialized) {
        gate->port.unlock(gate->port.ctx);
        return TIME_SYNC_GATE_UNAVAILABLE;
    }
    if (gate->waiting) {
        gate->port.unlock(gate->port.ctx);
        return TIME_SYNC_GATE_BUSY;
    }
    gate->request_seq += 1u;
    if (gate->request_seq == 0) {
        gate->request_seq = 1u;
    }
    gate->active_seq = gate->request_seq;
    gate->waiting = true;
    *seq = gate->active_seq;
    gate->port.unlock(gate->port.ctx);
    return TIME_SYNC_GATE_OK;
}

void time_sync_gate_cancel_request(time_sync_gate_t *gate, uint32_t seq)
{
    if (gate == NULL) {
        return;
    }
    gate->port.lock(gate->port.ctx);
    if (gate->active_seq == seq) {
        gate->waiting = false;
        gate->active_seq = 0;
    }
    gate->port.unlock(gate->port.ctx);
}

bool time_sync_gate_on_timeout(time_sync_gate_t *gate)
{
    if (gate == NULL) {
        return false;
    }
    bool committed = false;
    gate->port.lock(gate->port.ctx);
    if (gate->waiting && gate->active_seq != 0) {
        gate->waiting = false;
        gate->active_seq = 0;
        /* The decision and commit stay under the same lock so a success
         * callback cannot be overwritten after the lock is released. */
        gate->port.commit(false, 0, ESP_ERR_NOMI_TIMEOUT, gate->port.ctx);
        committed = true;
    }
    gate->port.unlock(gate->port.ctx);
    return committed;
}

bool time_sync_gate_on_success(time_sync_gate_t *gate, int64_t epoch)
{
    if (gate == NULL) {
        return false;
    }
    bool applied = false;
    gate->port.lock(gate->port.ctx);
    gate->waiting = false;
    gate->active_seq = 0;
    if (gate->network_ready) {
        gate->port.commit(true, epoch, ESP_OK, gate->port.ctx);
        applied = true;
    }
    gate->port.unlock(gate->port.ctx);
    return applied;
}

bool time_sync_gate_set_network_ready(time_sync_gate_t *gate, bool ready)
{
    if (gate == NULL) {
        return false;
    }
    bool need_init = false;
    gate->port.lock(gate->port.ctx);
    if (!ready) {
        gate->network_ready = false;
        gate->waiting = false;
        gate->active_seq = 0;
        gate->port.commit(false, 0, ESP_ERR_NOMI_UNAVAILABLE, gate->port.ctx);
    } else {
        gate->network_ready = true;
        if (!gate->sntp_initialized && !gate->sntp_initializing) {
            gate->sntp_initializing = true;
            need_init = true;
        }
    }
    gate->port.unlock(gate->port.ctx);
    return need_init;
}

void time_sync_gate_mark_sntp_initialized(time_sync_gate_t *gate)
{
    if (gate == NULL) {
        return;
    }
    gate->port.lock(gate->port.ctx);
    gate->sntp_initialized = true;
    gate->sntp_initializing = false;
    gate->port.unlock(gate->port.ctx);
}

bool time_sync_gate_is_network_ready(time_sync_gate_t *gate)
{
    if (gate == NULL) {
        return false;
    }
    gate->port.lock(gate->port.ctx);
    bool ready = gate->network_ready;
    gate->port.unlock(gate->port.ctx);
    return ready;
}
