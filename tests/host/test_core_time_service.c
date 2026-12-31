#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_time_port.h"
#include "nomi/time_internal.h"
#include "nomi/time_sync_gate.h"
#include "test_support.h"

#define SYNC_EPOCH 1707523200LL
#define SYNC_REAL_EPOCH 1707523200LL

static fake_time_port_t s_fake;

typedef struct {
    int lock_depth;
    int lock_calls;
    int unlock_calls;
    int commits;
    bool commit_outside_lock;
    bool last_success;
    int64_t last_epoch;
    esp_err_t last_error;
} gate_fake_t;

static gate_fake_t s_gate_fake;

static void gate_fake_lock(void *ctx)
{
    gate_fake_t *fake = ctx;
    fake->lock_depth += 1;
    fake->lock_calls += 1;
}

static void gate_fake_unlock(void *ctx)
{
    gate_fake_t *fake = ctx;
    if (fake->lock_depth <= 0) {
        fake->commit_outside_lock = true;
    }
    fake->lock_depth -= 1;
    fake->unlock_calls += 1;
}

static void gate_fake_commit(bool success, int64_t epoch, esp_err_t error,
                             void *ctx)
{
    gate_fake_t *fake = ctx;
    if (fake->lock_depth <= 0) {
        fake->commit_outside_lock = true;
    }
    fake->commits += 1;
    fake->last_success = success;
    fake->last_epoch = epoch;
    fake->last_error = error;
}

static int start_service(void)
{
    core_time_service_shutdown();
    fake_time_port_init(&s_fake);
    TEST_ASSERT(core_time_service_init(&s_fake.port) == ESP_OK);
    return 0;
}

static int test_uninitialized_and_null(void)
{
    core_time_service_shutdown();
    core_time_local_t local = {0};
    core_time_status_t status = {0};
    core_lunar_t lunar = {0};
    TEST_ASSERT(core_time_get_local(&local) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_time_get_status(&status) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_time_request_sync() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_time_get_local(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_time_get_status(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_time_get_lunar(NULL, &lunar) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(start_service() == 0);
    TEST_ASSERT(core_time_get_lunar(&local, NULL) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_initial_invalid_time(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_local_t local = {0};
    core_time_status_t status = {0};
    core_lunar_t lunar = {0};
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(!local.valid);
    TEST_ASSERT(local.year == 0 && local.month == 0 && local.day == 0);
    TEST_ASSERT(local.utc_offset_sec == 28800);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(!status.time_valid);
    TEST_ASSERT(!status.synced);
    TEST_ASSERT(status.last_sync_state == CORE_TIME_SYNC_NONE);
    TEST_ASSERT(status.last_sync_epoch == 0);
    TEST_ASSERT(status.last_sync_attempt_epoch == 0);
    TEST_ASSERT(status.last_error == ESP_OK);
    TEST_ASSERT(core_time_get_lunar(&local, &lunar) == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_sync_success_and_throttle(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_local_t local = {0};
    core_time_status_t status = {0};
    core_lunar_t lunar = {0};

    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    TEST_ASSERT(s_fake.request_calls == 1);
    TEST_ASSERT(!s_fake.request_called_under_lock);
    TEST_ASSERT(core_time_request_sync() == ESP_ERR_NOMI_BUSY);
    TEST_ASSERT(s_fake.request_calls == 1);

    core_time_service_on_sync_result(true, SYNC_EPOCH, ESP_OK);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.valid && local.synced);
    TEST_ASSERT(local.year == 2024 && local.month == 2 && local.day == 10);
    TEST_ASSERT(local.hour == 8 && local.minute == 0 && local.second == 0);
    TEST_ASSERT(local.weekday == 6);
    TEST_ASSERT(local.utc_offset_sec == 28800);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.time_valid && status.synced);
    TEST_ASSERT(status.last_sync_state == CORE_TIME_SYNC_OK);
    TEST_ASSERT(status.last_sync_epoch == SYNC_EPOCH);
    TEST_ASSERT(status.last_sync_attempt_epoch == 0);
    TEST_ASSERT(status.last_error == ESP_OK);
    TEST_ASSERT(core_time_get_lunar(&local, &lunar) == ESP_OK);
    TEST_ASSERT(lunar.year == 2024 && lunar.month == 1 && lunar.day == 1);
    TEST_ASSERT(strcmp(lunar.year_ganzhi, "甲辰") == 0);
    TEST_ASSERT(strcmp(lunar.zodiac, "龙") == 0);

    fake_time_port_advance(&s_fake, 2000);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.second == 2);

    fake_time_port_advance(&s_fake, 59999 - 2000);
    TEST_ASSERT(core_time_request_sync() == ESP_ERR_NOMI_BUSY);
    fake_time_port_advance(&s_fake, 1);
    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    TEST_ASSERT(s_fake.request_calls == 2);
    return 0;
}

static int test_failure_keeps_rtc_time(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_status_t status = {0};
    core_time_local_t local = {0};
    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    core_time_service_on_sync_result(true, SYNC_EPOCH, ESP_OK);
    fake_time_port_advance(&s_fake, 60000);
    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    core_time_service_on_sync_result(false, 0, ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.time_valid);
    TEST_ASSERT(!status.synced);
    TEST_ASSERT(status.last_sync_state == CORE_TIME_SYNC_FAILED);
    TEST_ASSERT(status.last_sync_epoch == SYNC_EPOCH);
    TEST_ASSERT(status.last_error == ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.valid && !local.synced);
    TEST_ASSERT(local.year == 2024 && local.month == 2 && local.day == 10);
    return 0;
}

static int test_invalid_failure_stays_invalid(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_status_t status = {0};
    core_time_local_t local = {0};
    TEST_ASSERT(core_time_request_sync() == ESP_OK);
    core_time_service_on_sync_result(false, 0, ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(!status.time_valid);
    TEST_ASSERT(!status.synced);
    TEST_ASSERT(status.last_sync_state == CORE_TIME_SYNC_FAILED);
    TEST_ASSERT(status.last_error == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(!local.valid);
    return 0;
}

static int test_timezone_switch_and_initial_valid(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_local_t local = {0};
    core_time_status_t status = {0};
    core_time_service_set_initial_epoch(SYNC_EPOCH, true);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.time_valid && !status.synced);
    TEST_ASSERT(status.last_sync_state == CORE_TIME_SYNC_NONE);
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.hour == 8 && local.utc_offset_sec == 28800);

    core_time_service_set_timezone("UTC");
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.hour == 0 && local.utc_offset_sec == 0);
    core_time_service_set_timezone("Asia/Shanghai");
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.hour == 8 && local.utc_offset_sec == 28800);
    core_time_service_set_timezone("unknown");
    TEST_ASSERT(core_time_get_local(&local) == ESP_OK);
    TEST_ASSERT(local.utc_offset_sec == 28800);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.time_valid && !status.synced);

    core_time_service_set_initial_epoch(0, true);
    TEST_ASSERT(core_time_get_status(&status) == ESP_OK);
    TEST_ASSERT(!status.time_valid);
    return 0;
}

static int test_lunar_errors(void)
{
    TEST_ASSERT(start_service() == 0);
    core_time_local_t local = {.year = 1899, .month = 12, .day = 31, .valid = true};
    core_lunar_t lunar = {0};
    TEST_ASSERT(core_time_get_lunar(&local, &lunar) == ESP_ERR_NOMI_UNSUPPORTED);
    local.year = 2024;
    local.month = 2;
    local.day = 10;
    TEST_ASSERT(core_time_get_lunar(&local, &lunar) == ESP_OK);
    local.valid = false;
    TEST_ASSERT(core_time_get_lunar(&local, &lunar) == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_sync_gate_serialization(void)
{
    memset(&s_gate_fake, 0, sizeof s_gate_fake);
    time_sync_gate_port_t port = {
        .ctx = &s_gate_fake,
        .lock = gate_fake_lock,
        .unlock = gate_fake_unlock,
        .commit = gate_fake_commit,
    };
    time_sync_gate_t gate;
    time_sync_gate_init(&gate, &port);
    uint32_t seq = 0;

    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq)
                == TIME_SYNC_GATE_UNAVAILABLE);
    TEST_ASSERT(time_sync_gate_set_network_ready(&gate, true));
    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq)
                == TIME_SYNC_GATE_UNAVAILABLE);
    TEST_ASSERT(!time_sync_gate_set_network_ready(&gate, true));
    time_sync_gate_mark_sntp_initialized(&gate);
    TEST_ASSERT(time_sync_gate_is_network_ready(&gate));
    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq) == TIME_SYNC_GATE_OK);
    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq) == TIME_SYNC_GATE_BUSY);
    TEST_ASSERT(time_sync_gate_on_success(&gate, SYNC_EPOCH));
    TEST_ASSERT(s_gate_fake.commits == 1);
    TEST_ASSERT(s_gate_fake.last_success
                && s_gate_fake.last_epoch == SYNC_EPOCH
                && s_gate_fake.last_error == ESP_OK);
    TEST_ASSERT(!time_sync_gate_on_timeout(&gate));
    TEST_ASSERT(s_gate_fake.commits == 1);

    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq) == TIME_SYNC_GATE_OK);
    time_sync_gate_cancel_request(&gate, seq);
    TEST_ASSERT(!time_sync_gate_on_timeout(&gate));
    TEST_ASSERT(s_gate_fake.commits == 1);

    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq) == TIME_SYNC_GATE_OK);
    TEST_ASSERT(time_sync_gate_on_timeout(&gate));
    TEST_ASSERT(s_gate_fake.commits == 2);
    TEST_ASSERT(!s_gate_fake.last_success
                && s_gate_fake.last_error == ESP_ERR_NOMI_TIMEOUT);

    TEST_ASSERT(!time_sync_gate_set_network_ready(&gate, false));
    TEST_ASSERT(s_gate_fake.commits == 3);
    TEST_ASSERT(!s_gate_fake.last_success
                && s_gate_fake.last_error == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(!time_sync_gate_on_success(&gate, SYNC_EPOCH));
    TEST_ASSERT(s_gate_fake.commits == 3);
    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq)
                == TIME_SYNC_GATE_UNAVAILABLE);
    TEST_ASSERT(!time_sync_gate_is_network_ready(&gate));

    TEST_ASSERT(!time_sync_gate_set_network_ready(&gate, true));
    TEST_ASSERT(time_sync_gate_begin_request(&gate, &seq) == TIME_SYNC_GATE_OK);
    TEST_ASSERT(time_sync_gate_on_success(&gate, SYNC_EPOCH));
    TEST_ASSERT(s_gate_fake.commits == 4);
    TEST_ASSERT(s_gate_fake.last_success);
    TEST_ASSERT(s_gate_fake.lock_depth == 0);
    TEST_ASSERT(s_gate_fake.lock_calls == s_gate_fake.unlock_calls);
    TEST_ASSERT(!s_gate_fake.commit_outside_lock);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_uninitialized_and_null", test_uninitialized_and_null},
        {"test_initial_invalid_time", test_initial_invalid_time},
        {"test_sync_success_and_throttle", test_sync_success_and_throttle},
        {"test_failure_keeps_rtc_time", test_failure_keeps_rtc_time},
        {"test_invalid_failure_stays_invalid", test_invalid_failure_stays_invalid},
        {"test_timezone_switch_and_initial_valid", test_timezone_switch_and_initial_valid},
        {"test_lunar_errors", test_lunar_errors},
        {"test_sync_gate_serialization", test_sync_gate_serialization},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    core_time_service_shutdown();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_time_service\n");
    return 0;
}
