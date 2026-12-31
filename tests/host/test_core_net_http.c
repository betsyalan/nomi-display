#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_net_port.h"
#include "nomi/net_internal.h"
#include "test_support.h"

static fake_net_port_t s_fake;
static uint8_t s_body[65536];

static int init_service(bool configured)
{
    core_net_service_shutdown();
    fake_net_port_init(&s_fake);
    TEST_ASSERT(core_net_service_init(&s_fake.port, NULL, NULL, configured)
                == ESP_OK);
    return 0;
}

static int make_io(core_net_http_get_t *io)
{
    memset(io, 0, sizeof *io);
    io->url = "https://example.com/weather";
    io->accept = "application/json";
    io->timeout_ms = 0;
    io->response_buf = s_body;
    io->response_cap = sizeof s_body;
    return 0;
}

static int test_unavailable_and_validation(void)
{
    core_net_http_get_t io;
    make_io(&io);
    core_net_service_shutdown();
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_net_http_get(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(init_service(false) == 0);
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(s_fake.http_calls == 0);
    TEST_ASSERT(core_net_set_credentials("home", "password123") == ESP_OK);
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(s_fake.http_calls == 0);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "10.0.0.2", -50)
                == ESP_OK);
    TEST_ASSERT(core_net_http_get(&io) == ESP_OK);
    TEST_ASSERT(s_fake.http_calls == 1);
    io.url = "http://example.com/";
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(s_fake.http_calls == 1);
    return 0;
}

static int test_success_and_errors(void)
{
    TEST_ASSERT(init_service(false) == 0);
    TEST_ASSERT(core_net_set_credentials("home", "password123") == ESP_OK);
    TEST_ASSERT(core_net_service_on_event(CORE_NET_EVENT_GOT_IP, "10.0.0.2", -50)
                == ESP_OK);
    core_net_http_get_t io;
    make_io(&io);
    s_fake.http_body = "{\"ok\":true}";
    s_fake.http_body_len = strlen(s_fake.http_body);
    s_fake.http_status = 200;
    TEST_ASSERT(core_net_http_get(&io) == ESP_OK);
    TEST_ASSERT(io.http_status == 200);
    TEST_ASSERT(io.response_len == s_fake.http_body_len);
    TEST_ASSERT(memcmp(io.response_buf, s_fake.http_body, io.response_len) == 0);
    TEST_ASSERT(s_fake.http_calls == 1);
    TEST_ASSERT(!s_fake.http_called_under_lock);
    TEST_ASSERT(strcmp(s_fake.last_url, "https://example.com/weather") == 0);
    TEST_ASSERT(strcmp(s_fake.last_accept, "application/json") == 0);
    TEST_ASSERT(s_fake.last_timeout_ms == 0);

    make_io(&io);
    s_fake.http_status = 404;
    s_fake.http_body = "missing";
    s_fake.http_body_len = strlen(s_fake.http_body);
    TEST_ASSERT(core_net_http_get(&io) == ESP_OK);
    TEST_ASSERT(io.http_status == 404);
    TEST_ASSERT(io.response_len == 7);

    make_io(&io);
    s_fake.http_result = ESP_ERR_NOMI_TIMEOUT;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_TIMEOUT);
    TEST_ASSERT(io.http_status == 0);
    TEST_ASSERT(io.response_len == 0);

    make_io(&io);
    s_fake.http_result = ESP_ERR_NOMI_UNAVAILABLE;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(io.http_status == 0 && io.response_len == 0);

    make_io(&io);
    s_fake.http_result = ESP_OK;
    s_fake.http_body = "1234567890";
    s_fake.http_body_len = 10;
    io.response_cap = 4;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(io.http_status == 0 && io.response_len == 0);
    s_fake.http_result = ESP_OK;
    s_fake.http_overflow = true;
    make_io(&io);
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    s_fake.http_overflow = false;

    make_io(&io);
    io.accept = NULL;
    s_fake.http_body = "";
    s_fake.http_body_len = 0;
    s_fake.http_status = 204;
    TEST_ASSERT(core_net_http_get(&io) == ESP_OK);
    TEST_ASSERT(s_fake.last_accept_null);
    TEST_ASSERT(io.http_status == 204 && io.response_len == 0);
    return 0;
}

static int test_failures_clear_outputs(void)
{
    core_net_http_get_t io;
    make_io(&io);
    core_net_service_shutdown();
    io.response_len = 77;
    io.http_status = 204;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(io.response_len == 0 && io.http_status == 0);

    TEST_ASSERT(init_service(true) == 0);
    make_io(&io);
    io.response_len = 77;
    io.http_status = 204;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(io.response_len == 0 && io.http_status == 0);

    make_io(&io);
    io.url = "http://example.com/";
    io.response_len = 77;
    io.http_status = 204;
    TEST_ASSERT(core_net_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(io.response_len == 0 && io.http_status == 0);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_unavailable_and_validation", test_unavailable_and_validation},
        {"test_success_and_errors", test_success_and_errors},
        {"test_failures_clear_outputs", test_failures_clear_outputs},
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
    printf("OK: test_core_net_http\n");
    return 0;
}
