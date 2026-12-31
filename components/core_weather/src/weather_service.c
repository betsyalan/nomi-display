#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nomi/weather_cache.h"
#include "nomi/weather_internal.h"
#include "nomi/weather_location.h"
#include "nomi/weather_provider.h"

static core_weather_port_t s_port;
static bool s_initialized;
static bool s_started;
static core_weather_settings_t s_settings;
static core_weather_snapshot_t s_snapshot;
static uint32_t s_generation;
static uint8_t s_backoff_step;
static bool s_manual_refresh;
static bool s_next_attempt_valid;
static uint64_t s_next_attempt_ms;
static bool s_auto_location_valid;
static double s_auto_latitude;
static double s_auto_longitude;
static char s_auto_name[CORE_WEATHER_NAME_MAX];
static bool s_auto_checked;
static bool s_auto_retry_valid;
static uint64_t s_auto_retry_ms;
static uint8_t s_response_buf[CORE_WEATHER_RESPONSE_MAX];

typedef struct {
    bool used;
    uint32_t token;
    core_weather_cb_t cb;
    void *user_ctx;
    core_ui_scope_t *scope;
    core_weather_sub_t *owner;
    bool active;
    bool scheduled;
    bool pending;
    bool posting;
    core_weather_snapshot_t pending_snapshot;
} weather_sub_node_t;

static weather_sub_node_t s_nodes[CORE_WEATHER_SUB_MAX];
static uint32_t s_next_sub_token;

static void copy_name(char *dst, size_t cap, const char *src)
{
    if (dst == NULL || cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= cap) {
        len = cap - 1;
        while (len > 0 && ((unsigned char)src[len] & 0xC0u) == 0x80u) {
            len -= 1;
        }
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void snapshot_defaults(bool preserve_fetching)
{
    bool fetching = preserve_fetching ? s_snapshot.fetching : false;
    memset(&s_snapshot, 0, sizeof s_snapshot);
    s_snapshot.fetching = fetching;
    s_snapshot.provider = CORE_WEATHER_PROVIDER_NONE;
    s_snapshot.condition = CORE_WEATHER_COND_UNKNOWN;
    s_snapshot.provider_condition_code = -1;
    s_snapshot.temp_min_c = NAN;
    s_snapshot.temp_max_c = NAN;
    s_snapshot.wind_direction_deg = 0xFFFF;
}

static void release_node_if_idle_locked(weather_sub_node_t *node)
{
    if (node->used && !node->active && !node->scheduled && !node->posting) {
        node->used = false;
        node->owner = NULL;
        node->cb = NULL;
        node->user_ctx = NULL;
        node->scope = NULL;
    }
}

static void update_snapshot_fresh(core_weather_snapshot_t *snapshot)
{
    bool time_valid = s_port.time_valid(s_port.ctx);
    int64_t now_epoch = time_valid ? s_port.now_epoch(s_port.ctx) : 0;
    snapshot->fresh = snapshot->available && time_valid
                      && now_epoch < snapshot->valid_until;
}

static void weather_dispatch(void *arg)
{
    if (!s_initialized || s_port.lock == NULL) {
        return;
    }
    weather_sub_node_t *node = arg;
    core_weather_snapshot_t snapshot;
    core_weather_cb_t cb = NULL;
    void *user_ctx = NULL;
    bool deliver = false;
    s_port.lock(s_port.ctx);
    node->scheduled = false;
    if (node->used && node->active && node->pending) {
        snapshot = node->pending_snapshot;
        node->pending = false;
        cb = node->cb;
        user_ctx = node->user_ctx;
        deliver = true;
    }
    release_node_if_idle_locked(node);
    s_port.unlock(s_port.ctx);
    if (deliver && cb != NULL) {
        update_snapshot_fresh(&snapshot);
        cb(&snapshot, user_ctx);
    }
}

static esp_err_t weather_post_node(weather_sub_node_t *node)
{
    if (!s_initialized || s_port.lock == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_port.lock(s_port.ctx);
    if (!node->used || !node->active) {
        release_node_if_idle_locked(node);
        s_port.unlock(s_port.ctx);
        return ESP_OK;
    }
    node->pending_snapshot = s_snapshot;
    node->pending = true;
    if (node->scheduled) {
        s_port.unlock(s_port.ctx);
        return ESP_OK;
    }
    node->scheduled = true;
    node->posting = true;
    core_ui_scope_t *scope = node->scope;
    s_port.unlock(s_port.ctx);
    esp_err_t error = s_port.scope_post != NULL
                          ? s_port.scope_post(s_port.ctx, scope, weather_dispatch,
                                              node)
                          : ESP_ERR_NOMI_NOT_READY;
    s_port.lock(s_port.ctx);
    node->posting = false;
    if (error != ESP_OK) {
        node->scheduled = false;
    }
    release_node_if_idle_locked(node);
    s_port.unlock(s_port.ctx);
    return error;
}

static void weather_publish(void)
{
    for (size_t i = 0; i < CORE_WEATHER_SUB_MAX; ++i) {
        (void)weather_post_node(&s_nodes[i]);
    }
}

static void weather_retry_pending(void)
{
    if (!s_initialized || s_port.lock == NULL) {
        return;
    }
    for (size_t i = 0; i < CORE_WEATHER_SUB_MAX; ++i) {
        bool retry = false;
        s_port.lock(s_port.ctx);
        retry = s_nodes[i].used && s_nodes[i].active && s_nodes[i].pending
                && !s_nodes[i].scheduled;
        s_port.unlock(s_port.ctx);
        if (retry) {
            (void)weather_post_node(&s_nodes[i]);
        }
    }
}

static void weather_scope_cleanup(void *arg)
{
    if (!s_initialized || s_port.lock == NULL) {
        return;
    }
    weather_sub_node_t *node = arg;
    s_port.lock(s_port.ctx);
    node->active = false;
    node->pending = false;
    node->scheduled = false;
    node->scope = NULL;
    node->owner = NULL;
    if (!node->posting) {
        node->used = false;
        node->cb = NULL;
        node->user_ctx = NULL;
    }
    s_port.unlock(s_port.ctx);
}

static core_weather_error_t map_error(esp_err_t error)
{
    switch (error) {
    case ESP_ERR_NOMI_TIMEOUT:
        return CORE_WEATHER_ERROR_TIMEOUT;
    case ESP_ERR_NOMI_VALIDATION:
        return CORE_WEATHER_ERROR_PARSE;
    case ESP_ERR_NOMI_UNSUPPORTED:
        return CORE_WEATHER_ERROR_UNSUPPORTED;
    case ESP_ERR_NOMI_STORAGE_IO:
    case ESP_ERR_NOMI_STORAGE_FULL:
    case ESP_ERR_NOMI_QUOTA:
        return CORE_WEATHER_ERROR_STORAGE;
    default:
        return CORE_WEATHER_ERROR_PROVIDER;
    }
}

static uint32_t next_backoff_ms(void)
{
    static const uint32_t delays[] = {
        CORE_WEATHER_RETRY_1_MS,
        CORE_WEATHER_RETRY_2_MS,
        CORE_WEATHER_RETRY_3_MS,
    };
    size_t index = s_backoff_step < 2 ? s_backoff_step : 2;
    if (s_backoff_step < 2) {
        s_backoff_step += 1;
    }
    return delays[index];
}

static bool auto_location_active(const core_weather_settings_t *settings)
{
    return settings->location_mode == WEATHER_LOCATION_AUTO_IP
           && !settings->has_location;
}

static bool location_changed(const core_weather_settings_t *settings)
{
    if (s_settings.location_mode != settings->location_mode) {
        return true;
    }
    if (s_settings.has_location != settings->has_location) {
        return true;
    }
    if (!settings->has_location) {
        return false;
    }
    return fabs(s_settings.latitude - settings->latitude) > 1e-6
           || fabs(s_settings.longitude - settings->longitude) > 1e-6;
}

static bool coordinates_match(const core_weather_settings_t *settings,
                              double latitude, double longitude)
{
    return settings->has_location
           && fabs(settings->latitude - latitude) <= 1e-6
           && fabs(settings->longitude - longitude) <= 1e-6;
}

static void apply_snapshot_from_observation(const weather_provider_result_t *result,
                                            const core_weather_settings_t *settings,
                                            int64_t fetched_at)
{
    const weather_observation_t *obs = &result->observation;
    s_snapshot.available = true;
    s_snapshot.fetching = false;
    s_snapshot.provider = result->provider;
    s_snapshot.condition = obs->condition;
    s_snapshot.provider_condition_code = obs->provider_condition_code;
    s_snapshot.temperature_c = obs->temperature_c;
    s_snapshot.temp_min_c = obs->has_temp_min ? obs->temp_min_c : NAN;
    s_snapshot.temp_max_c = obs->has_temp_max ? obs->temp_max_c : NAN;
    s_snapshot.humidity_pct = obs->has_humidity ? obs->humidity_pct : 0;
    s_snapshot.wind_speed_kmh = obs->has_wind_speed ? obs->wind_speed_kmh : 0.0f;
    s_snapshot.wind_direction_deg = obs->has_wind_direction
                                       ? obs->wind_direction_deg
                                       : 0xFFFF;
    s_snapshot.has_humidity = obs->has_humidity;
    s_snapshot.has_wind_speed = obs->has_wind_speed;
    s_snapshot.observed_at = obs->observed_at;
    s_snapshot.fetched_at = fetched_at;
    s_snapshot.valid_until = fetched_at
                             + (int64_t)settings->refresh_minutes * 60;
    copy_name(s_snapshot.location_name, sizeof s_snapshot.location_name,
              result->location_name);
    s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
    s_snapshot.fresh = false;
}

static void cache_from_snapshot(const core_weather_settings_t *settings,
                                bool auto_location,
                                core_weather_cache_t *cache)
{
    memset(cache, 0, sizeof *cache);
    cache->provider = s_snapshot.provider;
    cache->auto_location = auto_location;
    cache->latitude = settings->latitude;
    cache->longitude = settings->longitude;
    copy_name(cache->location_name, sizeof cache->location_name,
              s_snapshot.location_name);
    cache->fetched_at = s_snapshot.fetched_at;
    cache->observed_at = s_snapshot.observed_at;
    cache->valid_until = s_snapshot.valid_until;
    cache->condition = s_snapshot.condition;
    cache->provider_condition_code = s_snapshot.provider_condition_code;
    cache->temperature_c = s_snapshot.temperature_c;
    cache->has_temp_min = !isnan(s_snapshot.temp_min_c);
    cache->temp_min_c = s_snapshot.temp_min_c;
    cache->has_temp_max = !isnan(s_snapshot.temp_max_c);
    cache->temp_max_c = s_snapshot.temp_max_c;
    cache->has_humidity = s_snapshot.has_humidity;
    cache->humidity_pct = s_snapshot.humidity_pct;
    cache->has_wind_speed = s_snapshot.has_wind_speed;
    cache->wind_speed_kmh = s_snapshot.wind_speed_kmh;
    cache->has_wind_direction = s_snapshot.wind_direction_deg != 0xFFFF;
    cache->wind_direction_deg = s_snapshot.wind_direction_deg;
}

esp_err_t core_weather_service_init(const core_weather_port_t *port)
{
    if (port == NULL || port->lock == NULL || port->unlock == NULL
        || port->now_ms == NULL || port->time_valid == NULL
        || port->now_epoch == NULL || port->network_ready == NULL
        || port->http_get == NULL || port->cache_load == NULL
        || port->cache_write == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (s_initialized) {
        return ESP_ERR_NOMI_CONFLICT;
    }
    memset(&s_port, 0, sizeof s_port);
    memset(&s_settings, 0, sizeof s_settings);
    s_settings.enabled = false;
    s_settings.provider = WEATHER_PROVIDER_AUTO;
    s_settings.refresh_minutes = CORE_WEATHER_REFRESH_DEFAULT_MINUTES;
    s_settings.location_mode = WEATHER_LOCATION_AUTO_IP;
    snapshot_defaults(false);
    s_generation = 0;
    s_backoff_step = 0;
    s_manual_refresh = false;
    s_next_attempt_valid = false;
    s_next_attempt_ms = 0;
    s_auto_location_valid = false;
    s_auto_latitude = 0.0;
    s_auto_longitude = 0.0;
    memset(s_auto_name, 0, sizeof s_auto_name);
    s_auto_checked = false;
    s_auto_retry_valid = false;
    s_auto_retry_ms = 0;
    s_started = false;
    memset(s_nodes, 0, sizeof s_nodes);
    s_next_sub_token = 0;
    s_port = *port;
    s_initialized = true;
    return ESP_OK;
}

void core_weather_service_shutdown(void)
{
    if (s_initialized) {
        s_port.lock(s_port.ctx);
        s_initialized = false;
        s_port.unlock(s_port.ctx);
    }
    memset(&s_port, 0, sizeof s_port);
    memset(&s_settings, 0, sizeof s_settings);
    s_snapshot = (core_weather_snapshot_t){0};
    s_generation = 0;
    s_backoff_step = 0;
    s_manual_refresh = false;
    s_next_attempt_valid = false;
    s_next_attempt_ms = 0;
    s_auto_location_valid = false;
    s_auto_latitude = 0.0;
    s_auto_longitude = 0.0;
    memset(s_auto_name, 0, sizeof s_auto_name);
    s_auto_checked = false;
    s_auto_retry_valid = false;
    s_auto_retry_ms = 0;
    s_started = false;
    memset(s_nodes, 0, sizeof s_nodes);
    s_next_sub_token = 0;
}

void core_weather_service_apply_settings(const core_weather_settings_t *settings)
{
    if (settings == NULL || !s_initialized) {
        return;
    }
    s_port.lock(s_port.ctx);
    bool moved = location_changed(settings);
    bool provider_changed = s_settings.provider != settings->provider;
    bool refresh_changed = s_settings.refresh_minutes != settings->refresh_minutes;
    bool enabled_changed = s_settings.enabled != settings->enabled;
    bool manual_override = settings->has_location;
    bool name_changed = manual_override
                        && strcmp(s_settings.location_name,
                                  settings->location_name) != 0;
    if (moved) {
        snapshot_defaults(true);
        s_auto_location_valid = false;
        s_auto_latitude = 0.0;
        s_auto_longitude = 0.0;
        memset(s_auto_name, 0, sizeof s_auto_name);
        s_auto_checked = false;
        s_auto_retry_valid = false;
        s_auto_retry_ms = 0;
        s_generation += 1;
        s_next_attempt_valid = false;
        s_manual_refresh = false;
        s_backoff_step = 0;
        s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
        if (settings->enabled && !settings->has_location
            && settings->location_mode == WEATHER_LOCATION_MANUAL) {
            s_snapshot.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
        }
    }
    s_settings = *settings;
    copy_name(s_settings.location_name, sizeof s_settings.location_name,
              settings->location_name);
    if (name_changed && !moved) {
        copy_name(s_snapshot.location_name, sizeof s_snapshot.location_name,
                  s_settings.location_name);
        s_generation += 1;
    }
    if (!settings->enabled) {
        s_manual_refresh = false;
        s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
        s_next_attempt_valid = false;
        s_auto_retry_valid = false;
    } else if (!settings->has_location
               && settings->location_mode == WEATHER_LOCATION_MANUAL) {
        s_snapshot.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
    }
    if (provider_changed || refresh_changed || enabled_changed) {
        s_generation += 1;
        s_next_attempt_valid = false;
        s_manual_refresh = false;
    }
    s_port.unlock(s_port.ctx);
    weather_publish();
}

void core_weather_service_get_settings(core_weather_settings_t *out)
{
    if (out == NULL || !s_initialized) {
        return;
    }
    s_port.lock(s_port.ctx);
    *out = s_settings;
    s_port.unlock(s_port.ctx);
}

esp_err_t core_weather_service_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (s_started) {
        return ESP_OK;
    }
    size_t cache_len = 0;
    bool cache_present = s_port.cache_load(s_port.ctx, s_response_buf,
                                           sizeof s_response_buf,
                                           &cache_len) == ESP_OK;
    core_weather_cache_t cache = {0};
    bool cache_valid = cache_present
                       && weather_cache_decode(s_response_buf, cache_len, &cache)
                              == ESP_OK;
    bool time_valid = s_port.time_valid(s_port.ctx);
    int64_t now_epoch = time_valid ? s_port.now_epoch(s_port.ctx) : 0;
    uint64_t now_ms = s_port.now_ms(s_port.ctx);
    s_port.lock(s_port.ctx);
    s_started = true;
    bool auto_mode = auto_location_active(&s_settings);
    bool cache_kind_ok = cache_valid
                         && (auto_mode ? cache.auto_location
                                       : !cache.auto_location);
    bool cache_location_ok = cache_valid
                             && (auto_mode
                                 || coordinates_match(&s_settings, cache.latitude,
                                                      cache.longitude));
    if (cache_valid && cache_kind_ok && cache_location_ok) {
        s_snapshot.available = true;
        s_snapshot.fresh = false;
        s_snapshot.fetching = false;
        s_snapshot.provider = cache.provider;
        s_snapshot.fetched_at = cache.fetched_at;
        s_snapshot.observed_at = cache.observed_at;
        s_snapshot.valid_until = cache.valid_until;
        s_snapshot.condition = cache.condition;
        s_snapshot.provider_condition_code = cache.provider_condition_code;
        s_snapshot.temperature_c = cache.temperature_c;
        s_snapshot.temp_min_c = cache.has_temp_min ? cache.temp_min_c : NAN;
        s_snapshot.temp_max_c = cache.has_temp_max ? cache.temp_max_c : NAN;
        s_snapshot.humidity_pct = cache.has_humidity ? cache.humidity_pct : 0;
        s_snapshot.wind_speed_kmh = cache.has_wind_speed ? cache.wind_speed_kmh
                                                         : 0.0f;
        s_snapshot.wind_direction_deg = cache.has_wind_direction
                                            ? cache.wind_direction_deg
                                            : 0xFFFF;
        s_snapshot.has_humidity = cache.has_humidity;
        s_snapshot.has_wind_speed = cache.has_wind_speed;
        if (auto_mode) {
            s_auto_location_valid = true;
            s_auto_latitude = cache.latitude;
            s_auto_longitude = cache.longitude;
            copy_name(s_auto_name, sizeof s_auto_name, cache.location_name);
            s_auto_checked = false;
            s_auto_retry_valid = false;
            s_auto_retry_ms = 0;
            copy_name(s_snapshot.location_name, sizeof s_snapshot.location_name,
                      cache.location_name);
        } else if (s_settings.location_name[0] != '\0') {
            copy_name(s_snapshot.location_name, sizeof s_snapshot.location_name,
                      s_settings.location_name);
        } else {
            copy_name(s_snapshot.location_name, sizeof s_snapshot.location_name,
                      cache.location_name);
        }
        s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
        if (time_valid && cache.valid_until > now_epoch) {
            s_next_attempt_ms = now_ms
                                + (uint64_t)(cache.valid_until - now_epoch)
                                      * 1000u;
            s_next_attempt_valid = true;
        } else {
            s_next_attempt_valid = false;
        }
    }
    s_port.unlock(s_port.ctx);
    weather_publish();
    return ESP_OK;
}

esp_err_t core_weather_service_step(void)
{
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    weather_retry_pending();
    uint64_t now_ms = s_port.now_ms(s_port.ctx);
    bool time_valid = s_port.time_valid(s_port.ctx);
    int64_t now_epoch = time_valid ? s_port.now_epoch(s_port.ctx) : 0;
    bool network_ready = s_port.network_ready(s_port.ctx);
    s_port.lock(s_port.ctx);
    if (!s_initialized) {
        s_port.unlock(s_port.ctx);
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (s_snapshot.fetching) {
        s_port.unlock(s_port.ctx);
        return ESP_OK;
    }
    if (!s_settings.enabled) {
        bool changed = s_manual_refresh
                       || s_snapshot.last_error != CORE_WEATHER_ERROR_NONE
                       || s_snapshot.fetching || s_next_attempt_valid
                       || s_auto_retry_valid;
        s_manual_refresh = false;
        s_snapshot.fetching = false;
        s_next_attempt_valid = false;
        s_auto_retry_valid = false;
        s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
        s_port.unlock(s_port.ctx);
        if (changed) {
            weather_publish();
        }
        return ESP_OK;
    }
    bool auto_mode = auto_location_active(&s_settings);
    if (auto_mode) {
        if (!network_ready) {
            s_auto_checked = false;
            s_auto_retry_valid = false;
            s_auto_retry_ms = 0;
            bool changed = s_manual_refresh
                           || s_snapshot.last_error
                                  != CORE_WEATHER_ERROR_WAITING_NETWORK
                           || s_snapshot.fetching || s_next_attempt_valid;
            s_manual_refresh = false;
            s_next_attempt_valid = false;
            s_snapshot.last_error = CORE_WEATHER_ERROR_WAITING_NETWORK;
            s_port.unlock(s_port.ctx);
            if (changed) {
                weather_publish();
            }
            return ESP_OK;
        }
        if (!time_valid) {
            bool changed = s_manual_refresh
                           || s_snapshot.last_error
                                  != CORE_WEATHER_ERROR_WAITING_TIME
                           || s_snapshot.fetching || s_next_attempt_valid;
            s_manual_refresh = false;
            s_next_attempt_valid = false;
            s_snapshot.last_error = CORE_WEATHER_ERROR_WAITING_TIME;
            s_port.unlock(s_port.ctx);
            if (changed) {
                weather_publish();
            }
            return ESP_OK;
        }
        if (!s_auto_checked || !s_auto_location_valid) {
            if (s_auto_retry_valid && now_ms < s_auto_retry_ms) {
                s_port.unlock(s_port.ctx);
                return ESP_OK;
            }
            s_auto_retry_valid = false;
            uint32_t generation = s_generation;
            s_snapshot.fetching = true;
            s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
            s_port.unlock(s_port.ctx);
            weather_location_t location;
            memset(&location, 0, sizeof location);
            esp_err_t error = weather_location_fetch(
                s_port.http_get, s_port.ctx, s_response_buf,
                sizeof s_response_buf, &location);
            uint64_t after_ms = s_port.now_ms(s_port.ctx);
            s_port.lock(s_port.ctx);
            if (!s_initialized || generation != s_generation) {
                if (s_initialized) {
                    s_snapshot.fetching = false;
                    s_next_attempt_valid = false;
                    s_manual_refresh = false;
                }
                s_port.unlock(s_port.ctx);
                weather_publish();
                return ESP_OK;
            }
            s_snapshot.fetching = false;
            if (error == ESP_OK) {
                bool same = s_auto_location_valid
                            && fabs(s_auto_latitude - location.latitude) <= 1e-6
                            && fabs(s_auto_longitude - location.longitude)
                                   <= 1e-6;
                s_auto_location_valid = true;
                s_auto_latitude = location.latitude;
                s_auto_longitude = location.longitude;
                copy_name(s_auto_name, sizeof s_auto_name, location.location_name);
                s_auto_checked = true;
                s_auto_retry_valid = false;
                s_backoff_step = 0;
                if (!same) {
                    snapshot_defaults(false);
                    s_next_attempt_valid = false;
                    s_manual_refresh = false;
                } else {
                    copy_name(s_snapshot.location_name,
                              sizeof s_snapshot.location_name,
                              location.location_name);
                    s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
                }
                s_port.unlock(s_port.ctx);
                weather_publish();
                return ESP_OK;
            }
            if (s_auto_location_valid) {
                s_auto_checked = true;
                s_auto_retry_valid = false;
                /* Keep the old auto location and snapshot; continue to the
                 * weather refresh flow below. */
            } else {
                s_snapshot.last_error = CORE_WEATHER_ERROR_LOCATION_FAILED;
                s_manual_refresh = false;
                s_auto_retry_ms = after_ms + next_backoff_ms();
                s_auto_retry_valid = true;
                s_port.unlock(s_port.ctx);
                weather_publish();
                return ESP_OK;
            }
        }
    }

    core_weather_settings_t settings = s_settings;
    bool auto_source = auto_location_active(&s_settings);
    if (auto_source) {
        settings.has_location = true;
        settings.latitude = s_auto_latitude;
        settings.longitude = s_auto_longitude;
        copy_name(settings.location_name, sizeof settings.location_name,
                  s_auto_name);
    }
    if (!settings.has_location) {
        bool changed = s_manual_refresh
                       || s_snapshot.last_error
                              != CORE_WEATHER_ERROR_LOCATION_UNSET
                       || s_snapshot.fetching || s_next_attempt_valid;
        s_manual_refresh = false;
        s_next_attempt_valid = false;
        s_snapshot.fetching = false;
        s_snapshot.last_error = CORE_WEATHER_ERROR_LOCATION_UNSET;
        s_port.unlock(s_port.ctx);
        if (changed) {
            weather_publish();
        }
        return ESP_OK;
    }
    bool due = s_manual_refresh || !s_next_attempt_valid
               || now_ms >= s_next_attempt_ms;
    if (!due) {
        s_port.unlock(s_port.ctx);
        return ESP_OK;
    }
    if (!network_ready) {
        bool changed = s_manual_refresh
                       || s_snapshot.last_error
                              != CORE_WEATHER_ERROR_WAITING_NETWORK
                       || s_snapshot.fetching || s_next_attempt_valid;
        s_manual_refresh = false;
        s_next_attempt_valid = false;
        s_snapshot.last_error = CORE_WEATHER_ERROR_WAITING_NETWORK;
        s_port.unlock(s_port.ctx);
        if (changed) {
            weather_publish();
        }
        return ESP_OK;
    }
    if (!time_valid) {
        bool changed = s_manual_refresh
                       || s_snapshot.last_error
                              != CORE_WEATHER_ERROR_WAITING_TIME
                       || s_snapshot.fetching || s_next_attempt_valid;
        s_manual_refresh = false;
        s_next_attempt_valid = false;
        s_snapshot.last_error = CORE_WEATHER_ERROR_WAITING_TIME;
        s_port.unlock(s_port.ctx);
        if (changed) {
            weather_publish();
        }
        return ESP_OK;
    }
    uint32_t generation = s_generation;
    s_snapshot.fetching = true;
    s_snapshot.last_error = CORE_WEATHER_ERROR_NONE;
    s_manual_refresh = false;
    s_port.unlock(s_port.ctx);

    weather_provider_result_t result;
    memset(&result, 0, sizeof result);
    esp_err_t error = weather_provider_fetch(settings.provider, &settings,
                                             s_port.http_get, s_port.ctx,
                                             s_response_buf,
                                             sizeof s_response_buf, &result);
    uint64_t after_ms = s_port.now_ms(s_port.ctx);
    s_port.lock(s_port.ctx);
    if (!s_initialized || generation != s_generation) {
        if (s_initialized) {
            s_snapshot.fetching = false;
            s_next_attempt_valid = false;
            s_manual_refresh = false;
        }
        s_port.unlock(s_port.ctx);
        weather_publish();
        return ESP_OK;
    }
    if (error == ESP_OK) {
        apply_snapshot_from_observation(&result, &settings, now_epoch);
        s_backoff_step = 0;
        s_next_attempt_ms = after_ms
                            + (uint64_t)settings.refresh_minutes * 60u * 1000u;
        s_next_attempt_valid = true;
        core_weather_cache_t cache;
        cache_from_snapshot(&settings, auto_source, &cache);
        s_port.unlock(s_port.ctx);
        size_t cache_len = 0;
        esp_err_t cache_error = weather_cache_encode(&cache, s_response_buf,
                                                     sizeof s_response_buf,
                                                     &cache_len);
        s_port.lock(s_port.ctx);
        bool write_allowed = s_initialized && generation == s_generation;
        s_port.unlock(s_port.ctx);
        if (cache_error == ESP_OK && write_allowed) {
            cache_error = s_port.cache_write(s_port.ctx, s_response_buf,
                                             cache_len);
        }
        s_port.lock(s_port.ctx);
        if (s_initialized && generation == s_generation
            && cache_error != ESP_OK) {
            s_snapshot.last_error = CORE_WEATHER_ERROR_STORAGE;
        }
        s_port.unlock(s_port.ctx);
        weather_publish();
        return ESP_OK;
    }
    s_snapshot.fetching = false;
    s_snapshot.last_error = map_error(error);
    s_next_attempt_ms = after_ms + next_backoff_ms();
    s_next_attempt_valid = true;
    s_port.unlock(s_port.ctx);
    weather_publish();
    return ESP_OK;
}

esp_err_t core_weather_get_snapshot(core_weather_snapshot_t *out)
{
    if (out == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_port.lock(s_port.ctx);
    *out = s_snapshot;
    s_port.unlock(s_port.ctx);
    update_snapshot_fresh(out);
    return ESP_OK;
}

esp_err_t core_weather_request_refresh(void)
{
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_port.lock(s_port.ctx);
    if (!s_snapshot.fetching) {
        s_manual_refresh = true;
    }
    s_port.unlock(s_port.ctx);
    return ESP_OK;
}

esp_err_t core_weather_subscribe(core_ui_scope_t *scope, core_weather_cb_t cb,
                                 void *user_ctx, core_weather_sub_t *sub)
{
    if (scope == NULL || cb == NULL || sub == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (s_port.is_ui_task == NULL || !s_port.is_ui_task(s_port.ctx)
        || s_port.scope_post == NULL || s_port.scope_cleanup_add == NULL
        || s_port.scope_cleanup_remove == NULL || s_port.scope_cancel == NULL) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_port.lock(s_port.ctx);
    for (size_t i = 0; i < CORE_WEATHER_SUB_MAX; ++i) {
        if (s_nodes[i].used && s_nodes[i].owner == sub) {
            s_port.unlock(s_port.ctx);
            return ESP_ERR_NOMI_CONFLICT;
        }
    }
    weather_sub_node_t *node = NULL;
    for (size_t i = 0; i < CORE_WEATHER_SUB_MAX; ++i) {
        if (!s_nodes[i].used) {
            node = &s_nodes[i];
            break;
        }
    }
    if (node == NULL) {
        s_port.unlock(s_port.ctx);
        return ESP_ERR_NOMI_QUEUE_FULL;
    }
    memset(node, 0, sizeof *node);
    node->used = true;
    node->active = true;
    node->owner = sub;
    node->cb = cb;
    node->user_ctx = user_ctx;
    node->scope = scope;
    s_next_sub_token += 1u;
    if (s_next_sub_token == 0) {
        s_next_sub_token = 1u;
    }
    node->token = s_next_sub_token;
    sub->node = node;
    sub->token = node->token;
    s_port.unlock(s_port.ctx);

    esp_err_t error = s_port.scope_cleanup_add(s_port.ctx, scope,
                                               weather_scope_cleanup, node);
    if (error != ESP_OK) {
        s_port.lock(s_port.ctx);
        node->used = false;
        node->active = false;
        node->owner = NULL;
        sub->node = NULL;
        sub->token = 0;
        s_port.unlock(s_port.ctx);
        return error;
    }
    error = weather_post_node(node);
    if (error != ESP_OK) {
        (void)s_port.scope_cleanup_remove(s_port.ctx, scope,
                                          weather_scope_cleanup, node);
        s_port.lock(s_port.ctx);
        node->used = false;
        node->active = false;
        node->owner = NULL;
        sub->node = NULL;
        sub->token = 0;
        s_port.unlock(s_port.ctx);
    }
    return error;
}

esp_err_t core_weather_unsubscribe(core_weather_sub_t *sub)
{
    if (sub == NULL) {
        return ESP_ERR_NOMI_VALIDATION;
    }
    if (!s_initialized) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    if (s_port.is_ui_task == NULL || !s_port.is_ui_task(s_port.ctx)) {
        return ESP_ERR_NOMI_NOT_READY;
    }
    s_port.lock(s_port.ctx);
    weather_sub_node_t *node = NULL;
    for (size_t i = 0; i < CORE_WEATHER_SUB_MAX; ++i) {
        if (s_nodes[i].used && s_nodes[i].owner == sub) {
            node = &s_nodes[i];
            break;
        }
    }
    if (node == NULL) {
        sub->node = NULL;
        sub->token = 0;
        s_port.unlock(s_port.ctx);
        return ESP_OK;
    }
    core_ui_scope_t *scope = node->scope;
    node->active = false;
    node->pending = false;
    node->owner = NULL;
    sub->node = NULL;
    sub->token = 0;
    s_port.unlock(s_port.ctx);
    esp_err_t cancel_error = ESP_OK;
    if (scope != NULL && s_port.scope_cancel != NULL) {
        cancel_error = s_port.scope_cancel(s_port.ctx, scope, weather_dispatch,
                                           node);
    }
    bool cancel_ok = cancel_error == ESP_OK
                     || cancel_error == ESP_ERR_NOMI_NOT_FOUND
                     || cancel_error == ESP_ERR_NOMI_NOT_READY;
    if (!cancel_ok) {
        /* Leave cleanup registration and node reserved until scope cleanup. */
        return cancel_error;
    }
    esp_err_t remove_error = ESP_OK;
    if (scope != NULL && s_port.scope_cleanup_remove != NULL) {
        remove_error = s_port.scope_cleanup_remove(s_port.ctx, scope,
                                                   weather_scope_cleanup, node);
    }
    bool remove_ok = remove_error == ESP_OK
                     || remove_error == ESP_ERR_NOMI_NOT_FOUND
                     || remove_error == ESP_ERR_NOMI_NOT_READY;
    if (!remove_ok) {
        /* Keep the node reserved until the scope cleanup can release it. */
        return remove_error;
    }
    s_port.lock(s_port.ctx);
    node->scheduled = false;
    release_node_if_idle_locked(node);
    s_port.unlock(s_port.ctx);
    return ESP_OK;
}
