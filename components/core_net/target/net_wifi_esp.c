#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "nomi/net_internal.h"
#include "nomi/net_target.h"

#define NET_TAG "nomi.net"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static esp_netif_t *s_netif;
static esp_timer_handle_t s_retry_timer;
static bool s_started;
static bool s_wifi_started;

esp_err_t core_net_http_target_get(void *ctx, core_net_http_get_t *io);

static void target_lock(void *ctx)
{
    (void)ctx;
    portENTER_CRITICAL(&s_lock);
}

static void target_unlock(void *ctx)
{
    (void)ctx;
    portEXIT_CRITICAL(&s_lock);
}

static void retry_timer_cb(void *arg)
{
    (void)arg;
    core_net_service_on_retry_timer();
}

static void schedule_retry(void *ctx, uint32_t delay_ms)
{
    (void)ctx;
    if (s_retry_timer == NULL) {
        return;
    }
    (void)esp_timer_stop(s_retry_timer);
    if (delay_ms > 0) {
        (void)esp_timer_start_once(s_retry_timer,
                                   (uint64_t)delay_ms * 1000ull);
    }
}

static void cancel_retry(void *ctx)
{
    (void)ctx;
    if (s_retry_timer != NULL) {
        (void)esp_timer_stop(s_retry_timer);
    }
}

static esp_err_t set_credentials(void *ctx, const char *ssid,
                                 const char *password)
{
    (void)ctx;
    wifi_config_t config;
    memset(&config, 0, sizeof config);
    size_t ssid_len = strnlen(ssid, sizeof config.sta.ssid);
    size_t password_len = strnlen(password, sizeof config.sta.password);
    memcpy(config.sta.ssid, ssid, ssid_len);
    memcpy(config.sta.password, password, password_len);
    config.sta.threshold.authmode = WIFI_AUTH_WPA_PSK;
    esp_err_t error = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (error != ESP_OK) {
        return error;
    }
    (void)esp_wifi_disconnect();
    return ESP_OK;
}

static esp_err_t clear_credentials(void *ctx)
{
    (void)ctx;
    (void)esp_wifi_disconnect();
    esp_err_t error = esp_wifi_stop();
    if (error != ESP_OK && error != ESP_ERR_WIFI_NOT_STARTED) {
        return error;
    }
    s_wifi_started = false;
    error = esp_wifi_restore();
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_set_mode(WIFI_MODE_STA);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_start();
    if (error == ESP_OK) {
        s_wifi_started = true;
    }
    return error;
}

static esp_err_t connect_wifi(void *ctx)
{
    (void)ctx;
    return esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id,
                               void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        int8_t rssi = 0;
        wifi_ap_record_t record;
        if (esp_wifi_sta_get_ap_info(&record) == ESP_OK) {
            rssi = (int8_t)record.rssi;
        }
        (void)core_net_service_on_event(CORE_NET_EVENT_CONNECTED, NULL, rssi);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        (void)core_net_service_on_event(CORE_NET_EVENT_DISCONNECTED, NULL, 0);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        char ip[16] = {0};
        esp_ip4addr_ntoa(&event->ip_info.ip, ip, sizeof ip);
        int8_t rssi = 0;
        wifi_ap_record_t record;
        if (esp_wifi_sta_get_ap_info(&record) == ESP_OK) {
            rssi = (int8_t)record.rssi;
        }
        (void)core_net_service_on_event(CORE_NET_EVENT_GOT_IP, ip, rssi);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        (void)core_net_service_on_event(CORE_NET_EVENT_DISCONNECTED, NULL, 0);
    }
}

esp_err_t core_net_target_start(core_net_target_network_cb_t cb, void *ctx)
{
    if (s_started) {
        return ESP_OK;
    }
    esp_err_t error = esp_netif_init();
    if (error != ESP_OK && error != ESP_ERR_INVALID_STATE) {
        return error;
    }
    error = esp_event_loop_create_default();
    if (error != ESP_OK && error != ESP_ERR_INVALID_STATE) {
        return error;
    }
    s_netif = esp_netif_create_default_wifi_sta();
    if (s_netif == NULL) {
        return ESP_ERR_NO_MEM;
    }
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    error = esp_wifi_init(&init_config);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                       wifi_event_handler, NULL);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                       wifi_event_handler, NULL);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP,
                                       wifi_event_handler, NULL);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_set_mode(WIFI_MODE_STA);
    if (error != ESP_OK) {
        return error;
    }
    wifi_config_t stored;
    memset(&stored, 0, sizeof stored);
    bool configured = esp_wifi_get_config(WIFI_IF_STA, &stored) == ESP_OK
                      && stored.sta.ssid[0] != 0;
    const esp_timer_create_args_t timer_args = {
        .callback = retry_timer_cb,
        .arg = NULL,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "nomi_net_retry",
    };
    error = esp_timer_create(&timer_args, &s_retry_timer);
    if (error != ESP_OK) {
        return error;
    }
    core_net_port_t port = {
        .ctx = NULL,
        .set_credentials = set_credentials,
        .clear_credentials = clear_credentials,
        .connect = connect_wifi,
        .schedule_retry = schedule_retry,
        .cancel_retry = cancel_retry,
        .lock = target_lock,
        .unlock = target_unlock,
        .http_get = core_net_http_target_get,
    };
    error = core_net_service_init(&port, cb, ctx, configured);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_start();
    if (error != ESP_OK) {
        core_net_service_shutdown();
        return error;
    }
    s_wifi_started = true;
    s_started = true;
    ESP_LOGI(NET_TAG, "wifi started configured=%d", (int)configured);
    if (configured) {
        error = core_net_service_start();
        if (error != ESP_OK) {
            ESP_LOGW(NET_TAG, "wifi connect request: %s",
                     esp_err_to_name(error));
        }
    }
    return ESP_OK;
}

esp_err_t core_net_target_set_credentials(const char *ssid,
                                          const char *password)
{
    return core_net_set_credentials(ssid, password);
}

esp_err_t core_net_target_clear_credentials(void)
{
    return core_net_clear_credentials();
}
