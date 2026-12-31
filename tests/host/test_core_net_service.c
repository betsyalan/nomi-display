#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_net_port.h"
#include "nomi/net_internal.h"
#include "test_support.h"

static fake_net_port_t s_fake;
static int s_cb_calls;
static int s_cb_true_calls;
static int s_cb_under_lock;
static bool s_cb_last_ready;

static void network_cb(bool ready, void *ctx)
{
    fake_net_port_t *fake = ctx;
    s_cb_calls += 1;
    if (ready) {
        s_cb_true_calls += 1;
    }
    s_cb_last_ready = ready;
    if (fake->lock_depth > 0) {
        s_cb_under_lock = 1;
    }
}

static int start_service(bool configured)
{
    core_net_service_shutdown();
    fake_net_port_init(&s_fake);
    s_cb_calls = 0;
    s_cb_true_calls = 0;
    s_cb_under_lock = 0;
    s_cb_last_ready = false;
    TEST_ASSERT(core_net_service_init(&s_fake.port, network_cb, &s_fake,
                                      configured) == ESP_OK);
    return 0;
}

static int test_uninitialized_and_initial_state(void)
{
    core_net_status_t status = {0};
    core_net_service_shutdown();
    TEST_ASSERT(core_net_get_status(&status) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_net_service_start() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_net_set_credentials("ssid", "password") == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_net_clear_credentials() == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_net_get_status(NULL) == ESP_ERR_NOMI_VALIDATION);
    core_net_service_on_retry_timer();
    TEST_ASSERT(start_service(false) == 0);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_UNCONFIGURED);
    TEST_ASSERT(!status.configured && !status.ip_ready);
    TEST_ASSERT(status.ip_address[0] == '\0');
    TEST_ASSERT(status.rssi == 0);
    TEST_ASSERT(core_net_service_start() == ESP_OK);
    TEST_ASSERT(s_fake.connect_calls == 0);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "10.0.0.5", -40)
                == ESP_OK);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_UNCONFIGURED);
    TEST_ASSERT(!status.configured && !status.ip_ready);
    TEST_ASSERT(s_cb_calls == 0);
    return 0;
}

static int test_credentials_and_connection(void)
{
    TEST_ASSERT(start_service(false) == 0);
    core_net_status_t status = {0};
    TEST_ASSERT(core_net_set_credentials("home", "password123") == ESP_OK);
    TEST_ASSERT(s_fake.set_calls == 1);
    TEST_ASSERT(!s_fake.set_called_under_lock);
    TEST_ASSERT(strcmp(s_fake.last_ssid, "home") == 0);
    TEST_ASSERT(strcmp(s_fake.last_password, "password123") == 0);
    TEST_ASSERT(s_fake.connect_calls == 1);
    TEST_ASSERT(!s_fake.connect_called_under_lock);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.configured && status.state == CORE_NET_WIFI_CONNECTING);
    TEST_ASSERT(core_net_set_credentials("x", "short") == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(s_fake.set_calls == 1);

    s_fake.set_result = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_net_set_credentials("other", "password456")
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(s_fake.set_calls == 2);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.configured && status.state == CORE_NET_WIFI_CONNECTING);
    s_fake.set_result = ESP_OK;

    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_CONNECTING, NULL, 0)
                == ESP_OK);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_CONNECTED, NULL, -54)
                == ESP_OK);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_CONNECTED);
    TEST_ASSERT(status.rssi == -54 && !status.ip_ready);
    TEST_ASSERT(s_cb_calls == 0);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "192.168.1.23",
                                          -52) == ESP_OK);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_GOT_IP && status.ip_ready);
    TEST_ASSERT(strcmp(status.ip_address, "192.168.1.23") == 0);
    TEST_ASSERT(status.rssi == -52);
    TEST_ASSERT(s_cb_calls == 1 && s_cb_true_calls == 1 && s_cb_last_ready);
    TEST_ASSERT(s_cb_under_lock == 0);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "192.168.1.23",
                                          -52) == ESP_OK);
    TEST_ASSERT(s_cb_calls == 1);

    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_DISCONNECTED, NULL, 0)
                == ESP_OK);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_DISCONNECTED);
    TEST_ASSERT(!status.ip_ready && status.ip_address[0] == '\0');
    TEST_ASSERT(status.rssi == 0);
    TEST_ASSERT(s_cb_calls == 2 && !s_cb_last_ready);
    TEST_ASSERT(s_fake.schedule_retry_calls == 1
                && s_fake.last_retry_delay_ms == 1000);
    core_net_service_on_retry_timer();
    TEST_ASSERT(s_fake.connect_calls == 2);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_CONNECTING);
    return 0;
}

static int test_backoff_and_clear(void)
{
    TEST_ASSERT(start_service(false) == 0);
    core_net_status_t status = {0};
    TEST_ASSERT(core_net_set_credentials("home", "password123") == ESP_OK);
    const uint32_t expected[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_DISCONNECTED, NULL, 0)
                    == ESP_OK);
        TEST_ASSERT(s_fake.last_retry_delay_ms == expected[i]);
        core_net_service_on_retry_timer();
    }
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "10.0.0.5", -40)
                == ESP_OK);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_DISCONNECTED, NULL, 0)
                == ESP_OK);
    TEST_ASSERT(s_fake.last_retry_delay_ms == 1000);

    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "10.0.0.5", -40)
                == ESP_OK);
    int before_ready = s_cb_true_calls;
    int cancel_before = s_fake.cancel_retry_calls;
    TEST_ASSERT(core_net_clear_credentials() == ESP_OK);
    TEST_ASSERT(s_fake.clear_calls == 1);
    TEST_ASSERT(!s_fake.clear_called_under_lock);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_UNCONFIGURED);
    TEST_ASSERT(!status.configured && !status.ip_ready);
    TEST_ASSERT(status.ip_address[0] == '\0');
    TEST_ASSERT(s_fake.cancel_retry_calls > cancel_before);
    TEST_ASSERT(s_cb_true_calls == before_ready);
    TEST_ASSERT(!s_cb_last_ready);

    int cb_after_clear = s_cb_calls;
    int retries_after_clear = s_fake.schedule_retry_calls;
    int connects_after_clear = s_fake.connect_calls;
    const core_net_wifi_event_t stale[] = {
        CORE_NET_EVENT_GOT_IP, CORE_NET_EVENT_CONNECTED,
        CORE_NET_EVENT_CONNECTING, CORE_NET_EVENT_DISCONNECTED,
        CORE_NET_EVENT_FAILED,
    };
    for (size_t i = 0; i < sizeof stale / sizeof stale[0]; ++i) {
        const char *ip = stale[i] == CORE_NET_EVENT_GOT_IP ? "10.0.0.5" : NULL;
        TEST_ASSERT(core_net_service_on_event(stale[i], ip, -40) == ESP_OK);
        TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
        TEST_ASSERT(status.state == CORE_NET_WIFI_UNCONFIGURED);
        TEST_ASSERT(!status.configured && !status.ip_ready);
        TEST_ASSERT(status.ip_address[0] == '\0');
        TEST_ASSERT(status.rssi == 0);
    }
    TEST_ASSERT(s_cb_calls == cb_after_clear);
    TEST_ASSERT(s_fake.schedule_retry_calls == retries_after_clear);
    TEST_ASSERT(s_fake.connect_calls == connects_after_clear);

    s_fake.clear_result = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_net_clear_credentials() == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_UNCONFIGURED);
    s_fake.clear_result = ESP_OK;
    return 0;
}

static int test_initial_configured_and_events(void)
{
    TEST_ASSERT(start_service(true) == 0);
    core_net_status_t status = {0};
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.configured && status.state == CORE_NET_WIFI_DISCONNECTED);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "192.168.0.2", -60)
                == ESP_OK);
    TEST_ASSERT(s_cb_true_calls == 1);
    TEST_ASSERT(core_net_get_status(&status) == ESP_OK);
    TEST_ASSERT(status.state == CORE_NET_WIFI_GOT_IP && status.ip_ready);
    TEST_ASSERT(core_net_set_credentials("home", "password123") == ESP_OK);
    TEST_ASSERT(!s_cb_last_ready && s_cb_true_calls == 1);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "not-an-ip", 0)
                == ESP_OK);
    TEST_ASSERT(core_net_service_on_event((core_net_wifi_event_t)99, NULL, 0)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, NULL, 0)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_uninitialized_and_initial_state", test_uninitialized_and_initial_state},
        {"test_credentials_and_connection", test_credentials_and_connection},
        {"test_backoff_and_clear", test_backoff_and_clear},
        {"test_initial_configured_and_events", test_initial_configured_and_events},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    core_net_service_shutdown();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_net_service\n");
    return 0;
}
