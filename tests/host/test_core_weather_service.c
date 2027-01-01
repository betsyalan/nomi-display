#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_weather_port.h"
#include "nomi/weather_cache.h"
#include "nomi/weather_internal.h"
#include "nomi/weather_location.h"
#include "test_support.h"
#include "weather_fixtures.h"

#define TEST_EPOCH 1800000000LL

static fake_weather_port_t fake;
static core_weather_settings_t g_new_settings;
static int g_weather_cb_calls;
static core_weather_snapshot_t g_weather_last;

static void weather_callback(const core_weather_snapshot_t *snapshot,
                             void *user_ctx)
{
    (void)user_ctx;
    g_weather_cb_calls += 1;
    if (snapshot != NULL) {
        g_weather_last = *snapshot;
    }
}

static core_weather_settings_t make_settings(void)
{
    core_weather_settings_t settings = {0};
    settings.enabled = true;
    settings.provider = WEATHER_PROVIDER_OPEN_METEO;
    settings.has_location = true;
    settings.latitude = 31.2304;
    settings.longitude = 121.4737;
    settings.refresh_minutes = 30;
    settings.location_mode = WEATHER_LOCATION_AUTO_IP;
    (void)snprintf(settings.location_name, sizeof settings.location_name, "%s",
                   "测试市");
    return settings;
}

static core_weather_settings_t make_auto_settings(void)
{
    core_weather_settings_t settings = make_settings();
    settings.has_location = false;
    settings.latitude = 0.0;
    settings.longitude = 0.0;
    settings.location_name[0] = '\0';
    settings.location_mode = WEATHER_LOCATION_AUTO_IP;
    return settings;
}

static int set_fake_cache(const char *text)
{
    size_t len = strlen(text);
    if (len > sizeof fake.cache_buf) {
        return 1;
    }
    memcpy(fake.cache_buf, text, len);
    fake.cache_len = len;
    fake.cache_present = true;
    return 0;
}

static int setup(const core_weather_settings_t *settings, bool time_valid,
                 bool network_ready)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = time_valid;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = network_ready;
    if (core_weather_service_init(&fake.port) != ESP_OK) {
        return 1;
    }
    core_weather_service_apply_settings(settings);
    return core_weather_service_start() == ESP_OK ? 0 : 1;
}

static int test_uninitialized_and_validation(void)
{
    core_weather_service_shutdown();
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_service_init(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_weather_request_refresh() == ESP_ERR_NOMI_NOT_READY);
    fake_weather_port_init(&fake);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(core_weather_get_snapshot(NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_weather_request_refresh() == ESP_OK);
    return 0;
}

static int test_conditions_and_waiting_errors(void)
{
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(setup(&settings, true, false) == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fresh
                && snapshot.last_error == CORE_WEATHER_ERROR_WAITING_NETWORK);
    TEST_ASSERT(fake.http_calls == 0);

    fake.network_ready = true;
    fake.time_valid = false;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_WAITING_TIME);
    TEST_ASSERT(fake.http_calls == 0);

    fake.time_valid = true;
    settings.has_location = false;
    settings.location_mode = WEATHER_LOCATION_MANUAL;
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_LOCATION_UNSET);
    TEST_ASSERT(fake.http_calls == 0);

    settings.enabled = false;
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(fake.http_calls == 0);
    TEST_ASSERT(core_weather_request_refresh() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 0);
    return 0;
}

static int test_cache_load_and_freshness(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    settings.location_name[0] = '\0';
    fake_weather_port_init(&fake);
    memcpy(fake.cache_buf, WEATHER_CACHE_OK, strlen(WEATHER_CACHE_OK));
    fake.cache_len = strlen(WEATHER_CACHE_OK);
    fake.cache_present = true;
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.network_ready = false;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(snapshot.provider == CORE_WEATHER_PROVIDER_TENCENT);
    TEST_ASSERT(snapshot.condition == CORE_WEATHER_COND_CLOUDY);
    TEST_ASSERT(snapshot.temperature_c == 20.5f);
    TEST_ASSERT(snapshot.has_humidity && snapshot.has_wind_speed);
    TEST_ASSERT(snapshot.humidity_pct == 65);
    TEST_ASSERT(snapshot.wind_speed_kmh == 12.0f);
    TEST_ASSERT(strcmp(snapshot.location_name, "测试市") == 0);
    TEST_ASSERT(snapshot.fetched_at == 1767225600
                && snapshot.valid_until == 1767227400);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(fake.http_calls == 0);
    settings.latitude += 5e-7;
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    fake.now_epoch = 1767227400;
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.fresh && snapshot.available);
    fake.time_valid = false;
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.fresh);
    return 0;
}

static int test_cache_mismatch_and_corrupt(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    memcpy(fake.cache_buf, WEATHER_CACHE_OK, strlen(WEATHER_CACHE_OK));
    fake.cache_len = strlen(WEATHER_CACHE_OK);
    fake.cache_present = true;
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    settings.latitude = 30.0;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);

    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    memcpy(fake.cache_buf, "not json", 8);
    fake.cache_len = 8;
    fake.cache_present = true;
    fake.time_valid = true;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);
    return 0;
}

static int test_fetch_success_and_schedule(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(snapshot.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(snapshot.temperature_c == 7.2f);
    TEST_ASSERT(snapshot.has_humidity && snapshot.has_wind_speed);
    TEST_ASSERT(snapshot.humidity_pct == 83);
    TEST_ASSERT(snapshot.wind_speed_kmh == 17.8f);
    TEST_ASSERT(strcmp(snapshot.location_name, "测试市") == 0);
    TEST_ASSERT(snapshot.fetched_at == TEST_EPOCH);
    TEST_ASSERT(snapshot.valid_until == TEST_EPOCH + 1800);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(fake.cache_written && fake.cache_len > 0);
    TEST_ASSERT(fake.cache_write_calls == 1);
    TEST_ASSERT(fake.http_calls == 1);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.fetched_at == TEST_EPOCH
                && decoded.valid_until == TEST_EPOCH + 1800);

    fake.now_ms += 29u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_ms += 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    return 0;
}

static int test_failure_backoff_and_recovery(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    for (int i = 0; i < 5; ++i) {
        fake_weather_port_set_http(&fake, i, NULL, 0, ESP_ERR_NOMI_TIMEOUT);
    }
    fake_weather_port_set_http(&fake, 5, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fresh
                && snapshot.last_error == CORE_WEATHER_ERROR_TIMEOUT);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_ms += 59999;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_ms += 1;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    fake.now_ms += 5u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    fake.now_ms += 15u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 4);
    fake.now_ms += 15u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 5);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available
                && snapshot.last_error == CORE_WEATHER_ERROR_TIMEOUT);
    fake.now_ms += 15u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 6);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    return 0;
}

static void request_refresh_hook(void *arg)
{
    (void)arg;
    (void)core_weather_request_refresh();
}

static int test_manual_refresh_and_inflight_merge(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake.http_hook = request_refresh_hook;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_ms += 60u * 1000u;
    TEST_ASSERT(core_weather_request_refresh() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    return 0;
}

static void apply_settings_hook(void *arg)
{
    (void)arg;
    core_weather_service_apply_settings(&g_new_settings);
}

static int test_config_change_discards_inflight(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    g_new_settings = settings;
    g_new_settings.refresh_minutes = 60;
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake.http_hook = apply_settings_hook;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !fake.cache_written);
    TEST_ASSERT(fake.http_calls == 1);
    fake.http_hook = NULL;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available
                && snapshot.valid_until == TEST_EPOCH + 3600);
    return 0;
}

static int test_name_change_discards_inflight(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    g_new_settings = settings;
    (void)snprintf(g_new_settings.location_name,
                   sizeof g_new_settings.location_name, "%s", "新名");
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake.http_hook = apply_settings_hook;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !fake.cache_written);
    fake.http_hook = NULL;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(strcmp(snapshot.location_name, "新名") == 0);
    TEST_ASSERT(fake.http_calls == 2);
    return 0;
}

static int test_zero_optional_fields_roundtrip(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_ZERO, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.cache_written);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.has_humidity && snapshot.has_wind_speed);
    TEST_ASSERT(snapshot.humidity_pct == 0);
    TEST_ASSERT(snapshot.wind_speed_kmh == 0.0f);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.has_humidity && decoded.humidity_pct == 0);
    TEST_ASSERT(decoded.has_wind_speed && decoded.wind_speed_kmh == 0.0f);
    TEST_ASSERT(decoded.has_wind_direction && decoded.wind_direction_deg == 0);
    return 0;
}

static int test_missing_optional_fields_snapshot(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_MINIMAL, 200,
                               ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(!snapshot.has_humidity && !snapshot.has_wind_speed);
    TEST_ASSERT(snapshot.humidity_pct == 0);
    TEST_ASSERT(snapshot.wind_speed_kmh == 0.0f);
    TEST_ASSERT(fake.cache_written);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(!decoded.has_humidity && !decoded.has_wind_speed);
    return 0;
}

static int test_cache_write_failure_keeps_snapshot(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake.cache_write_result = ESP_ERR_NOMI_STORAGE_IO;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_STORAGE);
    TEST_ASSERT(!fake.cache_written);
    return 0;
}

static int test_subscriptions_and_scope_cleanup(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    core_weather_sub_t sub = {0};
    g_weather_cb_calls = 0;
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &sub)
                == ESP_OK);
    TEST_ASSERT(fake.post_count == 1 && fake.cleanup_count == 1);
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &sub)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);
    TEST_ASSERT(!g_weather_last.available);

    TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
    TEST_ASSERT(sub.node == NULL && sub.token == 0);
    TEST_ASSERT(fake.cleanup_count == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(g_weather_cb_calls == 1); /* no active subscription */
    TEST_ASSERT(fake.post_count == 0);

    core_weather_sub_t queued = {0};
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &queued)
                == ESP_OK);
    TEST_ASSERT(core_weather_unsubscribe(&queued) == ESP_OK);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);

    core_weather_sub_t scoped = {0};
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &scoped)
                == ESP_OK);
    fake_weather_scope_destroy(&fake, scope);
    TEST_ASSERT(fake.post_count == 0 && fake.cleanup_count == 0);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);
    TEST_ASSERT(core_weather_unsubscribe(&scoped) == ESP_OK);
    return 0;
}

static int test_repeated_subscription_cycles(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    g_weather_cb_calls = 0;

    for (int i = 0; i < 50; ++i) {
        core_weather_sub_t sub = {0};
        TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake,
                                           &sub) == ESP_OK);
        TEST_ASSERT(fake.post_count == 1 && fake.cleanup_count == 1);
        TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
        TEST_ASSERT(sub.node == NULL && sub.token == 0);
        TEST_ASSERT(fake.post_count == 0 && fake.cleanup_count == 0);
        TEST_ASSERT(core_weather_service_step() == ESP_OK);
        TEST_ASSERT(g_weather_cb_calls == 0);
    }

    for (int i = 0; i < 50; ++i) {
        core_weather_sub_t sub = {0};
        TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake,
                                           &sub) == ESP_OK);
        TEST_ASSERT(fake.post_count == 1 && fake.cleanup_count == 1);
        fake_weather_scope_destroy(&fake, scope);
        TEST_ASSERT(fake.post_count == 0 && fake.cleanup_count == 0);
        TEST_ASSERT(fake_weather_scope_process(&fake));
        TEST_ASSERT(g_weather_cb_calls == 0);
        TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
        TEST_ASSERT(sub.node == NULL && sub.token == 0);
        TEST_ASSERT(core_weather_service_step() == ESP_OK);
        TEST_ASSERT(g_weather_cb_calls == 0);
        TEST_ASSERT(fake.post_count == 0 && fake.cleanup_count == 0);
    }
    return 0;
}

static int test_subscription_latest_snapshot_and_fresh(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    core_weather_sub_t sub = {0};
    g_weather_cb_calls = 0;
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &sub)
                == ESP_OK);
    TEST_ASSERT(fake.post_count == 1);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.post_count == 1);
    TEST_ASSERT(g_weather_cb_calls == 0);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);
    TEST_ASSERT(g_weather_last.available && g_weather_last.fresh);
    TEST_ASSERT(g_weather_last.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
    return 0;
}

static int test_subscription_queue_full_retries(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    core_weather_sub_t sub = {0};
    g_weather_cb_calls = 0;
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &sub)
                == ESP_OK);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);
    g_weather_cb_calls = 0;
    for (int i = 0; i < 32; ++i) {
        fake.posts[i].scope = NULL;
        fake.posts[i].cb = NULL;
        fake.posts[i].arg = NULL;
    }
    fake.post_count = 32;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.post_count == 32);
    TEST_ASSERT(g_weather_cb_calls == 0);
    fake.post_count = 0;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.post_count == 1);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 1);
    TEST_ASSERT(g_weather_last.available && g_weather_last.fresh);
    TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
    return 0;
}

static int test_unsubscribe_requires_ui_and_propagates_errors(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.network_ready = true;
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    core_weather_sub_t sub = {0};
    g_weather_cb_calls = 0;
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, &sub)
                == ESP_OK);
    fake.ui_task = false;
    TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fake.cleanup_count == 1);
    TEST_ASSERT(sub.node != NULL && sub.token != 0);
    fake.ui_task = true;
    fake.scope_cleanup_remove_result = ESP_ERR_NOMI_UNAVAILABLE;
    TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(fake.cleanup_count == 1);
    TEST_ASSERT(sub.node == NULL && sub.token == 0);
    fake.scope_cleanup_remove_result = ESP_OK;
    fake_weather_scope_destroy(&fake, scope);
    TEST_ASSERT(fake.cleanup_count == 0);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    TEST_ASSERT(g_weather_cb_calls == 0);

    core_ui_scope_t *scope2 = (core_ui_scope_t *)0x5678;
    core_weather_sub_t sub2 = {0};
    TEST_ASSERT(core_weather_subscribe(scope2, weather_callback, &fake, &sub2)
                == ESP_OK);
    fake.scope_cancel_result = ESP_ERR_NOMI_UNAVAILABLE;
    TEST_ASSERT(core_weather_unsubscribe(&sub2) == ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(fake.cleanup_count == 1);
    fake.scope_cancel_result = ESP_OK;
    fake_weather_scope_destroy(&fake, scope2);
    TEST_ASSERT(fake.cleanup_count == 0);
    return 0;
}

static int test_scope_cleanup_does_not_write_freed_sub(void)
{
    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.network_ready = true;
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_ui_scope_t *scope = (core_ui_scope_t *)0x1234;
    core_weather_sub_t *sub = malloc(sizeof *sub);
    TEST_ASSERT(sub != NULL);
    memset(sub, 0, sizeof *sub);
    TEST_ASSERT(core_weather_subscribe(scope, weather_callback, &fake, sub)
                == ESP_OK);
    free(sub);
    fake_weather_scope_destroy(&fake, scope);
    TEST_ASSERT(fake.cleanup_count == 0);
    TEST_ASSERT(fake_weather_scope_process(&fake));
    return 0;
}

static int test_auto_location_then_weather(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(strcmp(fake.last_accept, "application/json") == 0);
    TEST_ASSERT(fake.last_timeout_ms == 8000);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(!fake.cache_written);

    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(snapshot.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(snapshot.temperature_c == 7.2f);
    TEST_ASSERT(snapshot.has_humidity && snapshot.humidity_pct == 83);
    TEST_ASSERT(snapshot.has_wind_speed && snapshot.wind_speed_kmh == 17.8f);
    TEST_ASSERT(strcmp(snapshot.location_name, "深圳") == 0);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(strstr(fake.urls[1], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[1], "latitude=22.5455") != NULL
                && strstr(fake.urls[1], "longitude=114.0683") != NULL);
    TEST_ASSERT(fake.cache_written && fake.cache_write_calls == 1);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 22.5455444
                && decoded.longitude == 114.0682947);
    TEST_ASSERT(strcmp(decoded.location_name, "深圳") == 0);

    fake.now_ms += 29u * 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    fake.now_ms += 60u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    TEST_ASSERT(strstr(fake.urls[2], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strcmp(fake.urls[1], fake.urls[2]) == 0);

    (void)snprintf(settings.location_name, sizeof settings.location_name, "%s",
                   "配置名");
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(strcmp(snapshot.location_name, "深圳") == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    return 0;
}

static int test_auto_location_waits_for_network_and_time(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = false;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 2, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 3, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available
                && snapshot.last_error == CORE_WEATHER_ERROR_WAITING_NETWORK);
    TEST_ASSERT(fake.http_calls == 0);

    fake.network_ready = true;
    fake.time_valid = false;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_WAITING_TIME);
    TEST_ASSERT(fake.http_calls == 0);

    fake.time_valid = true;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE
                && !snapshot.available);

    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(fake.http_calls == 2);

    fake.network_ready = false;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_WAITING_NETWORK);
    TEST_ASSERT(snapshot.available);
    TEST_ASSERT(fake.http_calls == 2);
    fake.network_ready = true;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    TEST_ASSERT(strcmp(fake.urls[2], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 4);
    TEST_ASSERT(strstr(fake.urls[3], "api.open-meteo.com") != NULL);

    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.now_ms = 0;
    fake.network_ready = false;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_SHANGHAI, 200,
                               ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f
                && strcmp(snapshot.location_name, "上海") == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available
                && snapshot.last_error == CORE_WEATHER_ERROR_WAITING_NETWORK);
    TEST_ASSERT(fake.http_calls == 0);
    fake.network_ready = true;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 7.2f
                && strcmp(snapshot.location_name, "上海") == 0);
    return 0;
}

static int test_manual_location_overrides_auto(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_settings();
    TEST_ASSERT(settings.location_mode == WEATHER_LOCATION_AUTO_IP);
    TEST_ASSERT(settings.has_location);
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strstr(fake.urls[0], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[0], "latitude=31.2304") != NULL
                && strstr(fake.urls[0], "longitude=121.4737") != NULL);
    TEST_ASSERT(strstr(fake.urls[0], "ipwho.is") == NULL);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(strcmp(snapshot.location_name, "测试市") == 0);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(!decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 31.2304 && decoded.longitude == 121.4737);
    TEST_ASSERT(strcmp(decoded.location_name, "测试市") == 0);
    return 0;
}

static int test_manual_mode_requires_location(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    settings.location_mode = WEATHER_LOCATION_MANUAL;
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_LOCATION_UNSET);
    TEST_ASSERT(fake.http_calls == 0 && !fake.cache_written);

    settings.location_mode = WEATHER_LOCATION_AUTO_IP;
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    return 0;
}

static int test_auto_location_failure_backoff(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, NULL, 0, ESP_ERR_NOMI_TIMEOUT);
    fake_weather_port_set_http(&fake, 1, NULL, 0, ESP_ERR_NOMI_TIMEOUT);
    fake_weather_port_set_http(&fake, 2, NULL, 0, ESP_ERR_NOMI_TIMEOUT);
    fake_weather_port_set_http(&fake, 3, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 4, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_LOCATION_FAILED);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(!fake.cache_written);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);

    fake.now_ms += 59999;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_ms += 1;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_LOCATION_FAILED);

    fake.now_ms += 5u * 60u * 1000u - 1u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    fake.now_ms += 1;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);

    fake.now_ms += 15u * 60u * 1000u - 1u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    fake.now_ms += 1;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 4);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(!fake.cache_written);

    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 5);
    TEST_ASSERT(strcmp(fake.urls[3], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(strstr(fake.urls[4], "api.open-meteo.com") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    return 0;
}

static int test_auto_location_failure_keeps_cached_location(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_ms = 0;
    fake.now_epoch = 1767227400;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, NULL, 0, ESP_ERR_NOMI_TIMEOUT);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && !snapshot.fresh);
    TEST_ASSERT(snapshot.temperature_c == 18.0f);
    TEST_ASSERT(strcmp(snapshot.location_name, "上海") == 0);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);

    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(strstr(fake.urls[1], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[1], "latitude=31.2304") != NULL
                && strstr(fake.urls[1], "longitude=121.4737") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(snapshot.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
    TEST_ASSERT(snapshot.temperature_c == 7.2f);
    TEST_ASSERT(strcmp(snapshot.location_name, "上海") == 0);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 31.2304 && decoded.longitude == 121.4737);
    TEST_ASSERT(strcmp(decoded.location_name, "上海") == 0);
    TEST_ASSERT(decoded.temperature_c == 7.2f);

    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_ms = 0;
    fake.now_epoch = 1767226000;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, NULL, 0, ESP_ERR_NOMI_UNAVAILABLE);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(fake.cache_write_calls == 0);
    return 0;
}

static int test_auto_location_cache_revalidates_and_changes(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.now_ms = 0;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_SHANGHAI, 200,
                               ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f
                && strcmp(snapshot.location_name, "上海") == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 18.0f
                && snapshot.last_error == CORE_WEATHER_ERROR_NONE
                && strcmp(snapshot.location_name, "上海") == 0);
    TEST_ASSERT(fake.cache_write_calls == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    fake.now_epoch = 1767227400;
    fake.now_ms = 1400u * 1000u;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(strstr(fake.urls[1], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[1], "latitude=31.2304") != NULL
                && strstr(fake.urls[1], "longitude=121.4737") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 7.2f
                && strcmp(snapshot.location_name, "上海") == 0);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location && decoded.latitude == 31.2304
                && decoded.longitude == 121.4737
                && strcmp(decoded.location_name, "上海") == 0);

    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.now_ms = 0;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.temperature_c == 18.0f
                && strcmp(snapshot.location_name, "上海") == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(snapshot.location_name[0] == '\0');
    TEST_ASSERT(fake.cache_write_calls == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(strstr(fake.urls[1], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[1], "latitude=22.5455") != NULL
                && strstr(fake.urls[1], "longitude=114.0683") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && snapshot.temperature_c == 7.2f
                && strcmp(snapshot.location_name, "深圳") == 0);
    memset(&decoded, 0, sizeof decoded);
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 22.5455444
                && decoded.longitude == 114.0682947);
    TEST_ASSERT(strcmp(decoded.location_name, "深圳") == 0);

    core_weather_service_shutdown();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_OK) == 0);
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.now_ms = 0;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    memset(&decoded, 0, sizeof decoded);
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location);

    core_weather_service_shutdown();
    settings = make_settings();
    fake_weather_port_init(&fake);
    TEST_ASSERT(set_fake_cache(WEATHER_CACHE_AUTO_OK) == 0);
    fake.time_valid = true;
    fake.now_epoch = 1767226000;
    fake.now_ms = 0;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strstr(fake.urls[0], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[0], "latitude=31.2304") != NULL
                && strstr(fake.urls[0], "longitude=121.4737") != NULL);
    memset(&decoded, 0, sizeof decoded);
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(!decoded.auto_location);
    return 0;
}

static int test_manual_auto_transitions_clear_state(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 2, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 3, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 4, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    TEST_ASSERT(fake.http_calls == 2);

    core_weather_settings_t manual = make_settings();
    core_weather_service_apply_settings(&manual);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.location_name[0] == '\0');
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    TEST_ASSERT(strstr(fake.urls[2], "api.open-meteo.com") != NULL);
    TEST_ASSERT(strstr(fake.urls[2], "latitude=31.2304") != NULL
                && strstr(fake.urls[2], "longitude=121.4737") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "测试市") == 0);
    core_weather_cache_t decoded = {0};
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(!decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 31.2304 && decoded.longitude == 121.4737);
    TEST_ASSERT(strcmp(decoded.location_name, "测试市") == 0);

    manual.location_name[0] = '\0';
    core_weather_service_apply_settings(&manual);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.location_name[0] == '\0');

    manual.has_location = false;
    manual.latitude = 0.0;
    manual.longitude = 0.0;
    manual.location_mode = WEATHER_LOCATION_AUTO_IP;
    core_weather_service_apply_settings(&manual);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.location_name[0] == '\0');
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 4);
    TEST_ASSERT(strcmp(fake.urls[3], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 5);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    memset(&decoded, 0, sizeof decoded);
    TEST_ASSERT(weather_cache_decode(fake.cache_buf, fake.cache_len, &decoded)
                == ESP_OK);
    TEST_ASSERT(decoded.auto_location);
    TEST_ASSERT(decoded.latitude == 22.5455444
                && decoded.longitude == 114.0682947);
    TEST_ASSERT(strcmp(decoded.location_name, "深圳") == 0);
    return 0;
}

static int test_auto_location_config_change_discards_result(void)
{
    core_weather_service_shutdown();
    core_weather_settings_t settings = make_auto_settings();
    g_new_settings = settings;
    g_new_settings.refresh_minutes = 60;
    fake_weather_port_init(&fake);
    fake.time_valid = true;
    fake.now_epoch = TEST_EPOCH;
    fake.now_ms = 0;
    fake.network_ready = true;
    fake_weather_port_set_http(&fake, 0, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 1, WEATHER_IP_GEOLOCATION_ZH, 200, ESP_OK);
    fake_weather_port_set_http(&fake, 2, WEATHER_OPEN_METEO_OK, 200, ESP_OK);
    fake.http_hook = apply_settings_hook;
    TEST_ASSERT(core_weather_service_init(&fake.port) == ESP_OK);
    core_weather_service_apply_settings(&settings);
    TEST_ASSERT(core_weather_service_start() == ESP_OK);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 1);
    TEST_ASSERT(strcmp(fake.urls[0], CORE_WEATHER_GEOIP_URL) == 0);
    core_weather_snapshot_t snapshot = {0};
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(!snapshot.available && !snapshot.fetching);
    TEST_ASSERT(snapshot.last_error == CORE_WEATHER_ERROR_NONE);
    TEST_ASSERT(!fake.cache_written && fake.cache_write_calls == 0);

    fake.http_hook = NULL;
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 2);
    TEST_ASSERT(strcmp(fake.urls[1], CORE_WEATHER_GEOIP_URL) == 0);
    TEST_ASSERT(core_weather_service_step() == ESP_OK);
    TEST_ASSERT(fake.http_calls == 3);
    TEST_ASSERT(strstr(fake.urls[2], "api.open-meteo.com") != NULL);
    TEST_ASSERT(core_weather_get_snapshot(&snapshot) == ESP_OK);
    TEST_ASSERT(snapshot.available && snapshot.fresh
                && strcmp(snapshot.location_name, "深圳") == 0);
    TEST_ASSERT(snapshot.valid_until == TEST_EPOCH + 3600);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_uninitialized_and_validation", test_uninitialized_and_validation},
        {"test_conditions_and_waiting_errors", test_conditions_and_waiting_errors},
        {"test_cache_load_and_freshness", test_cache_load_and_freshness},
        {"test_cache_mismatch_and_corrupt", test_cache_mismatch_and_corrupt},
        {"test_fetch_success_and_schedule", test_fetch_success_and_schedule},
        {"test_failure_backoff_and_recovery", test_failure_backoff_and_recovery},
        {"test_manual_refresh_and_inflight_merge",
         test_manual_refresh_and_inflight_merge},
        {"test_config_change_discards_inflight",
         test_config_change_discards_inflight},
        {"test_name_change_discards_inflight",
         test_name_change_discards_inflight},
        {"test_cache_write_failure_keeps_snapshot",
         test_cache_write_failure_keeps_snapshot},
        {"test_zero_optional_fields_roundtrip",
         test_zero_optional_fields_roundtrip},
        {"test_missing_optional_fields_snapshot",
         test_missing_optional_fields_snapshot},
        {"test_subscriptions_and_scope_cleanup",
         test_subscriptions_and_scope_cleanup},
        {"test_repeated_subscription_cycles",
         test_repeated_subscription_cycles},
        {"test_subscription_latest_snapshot_and_fresh",
         test_subscription_latest_snapshot_and_fresh},
        {"test_subscription_queue_full_retries",
         test_subscription_queue_full_retries},
        {"test_unsubscribe_requires_ui_and_propagates_errors",
         test_unsubscribe_requires_ui_and_propagates_errors},
        {"test_scope_cleanup_does_not_write_freed_sub",
         test_scope_cleanup_does_not_write_freed_sub},
        {"test_auto_location_then_weather", test_auto_location_then_weather},
        {"test_auto_location_waits_for_network_and_time",
         test_auto_location_waits_for_network_and_time},
        {"test_manual_location_overrides_auto", test_manual_location_overrides_auto},
        {"test_manual_mode_requires_location", test_manual_mode_requires_location},
        {"test_auto_location_failure_backoff",
         test_auto_location_failure_backoff},
        {"test_auto_location_failure_keeps_cached_location",
         test_auto_location_failure_keeps_cached_location},
        {"test_auto_location_cache_revalidates_and_changes",
         test_auto_location_cache_revalidates_and_changes},
        {"test_manual_auto_transitions_clear_state",
         test_manual_auto_transitions_clear_state},
        {"test_auto_location_config_change_discards_result",
         test_auto_location_config_change_discards_result},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    core_weather_service_shutdown();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_weather_service\n");
    return 0;
}
