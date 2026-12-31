#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/net_internal.h"
#include "test_support.h"

static int test_credentials(void)
{
    TEST_ASSERT(net_validate_credentials("a", "12345678") == ESP_OK);
    char ssid32[33];
    memset(ssid32, 's', 32);
    ssid32[32] = '\0';
    char pass63[64];
    memset(pass63, 'p', 63);
    pass63[63] = '\0';
    TEST_ASSERT(net_validate_credentials(ssid32, pass63) == ESP_OK);
    TEST_ASSERT(net_validate_credentials("ssid", "0123456789ABCDEF"
                                                 "0123456789abcdef"
                                                 "0123456789ABCDEF"
                                                 "0123456789abcdef") == ESP_OK);
    TEST_ASSERT(net_validate_credentials(NULL, "12345678") == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("ssid", NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("", "12345678") == ESP_ERR_NOMI_VALIDATION);
    char ssid33[34];
    memset(ssid33, 's', 33);
    ssid33[33] = '\0';
    TEST_ASSERT(net_validate_credentials(ssid33, "12345678") == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("ssid", "1234567") == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("ssid", "1234\n678") == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("ssid", "1234567\u00e9") == ESP_ERR_NOMI_VALIDATION);
    char hex63[65];
    memset(hex63, 'a', 64);
    hex63[64] = '\0';
    TEST_ASSERT(net_validate_credentials("ssid", hex63) == ESP_OK);
    hex63[63] = 'g';
    TEST_ASSERT(net_validate_credentials("ssid", hex63) == ESP_ERR_NOMI_VALIDATION);
    char pass65[66];
    memset(pass65, 'p', 65);
    pass65[65] = '\0';
    TEST_ASSERT(net_validate_credentials("ssid", pass65) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_validate_credentials("ssid", "1234 678")
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_http_validation(void)
{
    uint8_t body[16];
    core_net_http_get_t io = {
        .url = "https://example.com/a",
        .accept = "application/json",
        .timeout_ms = 0,
        .response_buf = body,
        .response_cap = sizeof body,
    };
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    TEST_ASSERT(net_validate_http_get(NULL) == ESP_ERR_NOMI_VALIDATION);
    io.url = "http://example.com/";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https:///path";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https:// ";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://?x";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://#fragment";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://example.com/a\r\nX-Evil: 1";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://exa\tmple.com/";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://example.com/a b";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.url = "https://example.com";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.url = "https://[::1]/";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.url = "https://example.com/";
    io.response_buf = NULL;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.response_buf = body;
    io.response_cap = 0;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.response_cap = CORE_NET_RESPONSE_MAX + 1;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.response_cap = CORE_NET_RESPONSE_MAX;
    io.timeout_ms = 999;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.timeout_ms = 15001;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.timeout_ms = 15000;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.timeout_ms = 1000;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.timeout_ms = 0;
    io.accept = "text/plain\r\nX: y";
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    char accept64[65];
    memset(accept64, 'a', 64);
    accept64[64] = '\0';
    io.accept = accept64;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    char accept65[66];
    memset(accept65, 'a', 65);
    accept65[65] = '\0';
    io.accept = accept65;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    io.accept = NULL;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.response_cap = 1;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_OK);
    io.response_cap = CORE_NET_RESPONSE_MAX;
    char url513[514];
    url513[0] = '\0';
    memset(url513, 'a', 513);
    url513[513] = '\0';
    io.url = url513;
    TEST_ASSERT(net_validate_http_get(&io) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(net_http_timeout_ms(0) == 5000);
    TEST_ASSERT(net_http_timeout_ms(2500) == 2500);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_credentials", test_credentials},
        {"test_http_validation", test_http_validation},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_net_validate\n");
    return 0;
}
