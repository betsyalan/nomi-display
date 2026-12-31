#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "fake_ui_port.h"
#include "nomi/ui.h"
#include "nomi/ui_internal.h"
#include "test_support.h"

typedef struct {
    int value;
    core_ui_scope_t *scope_to_destroy;
} callback_arg_t;

static int g_log[64];
static size_t g_log_count;
static core_ui_scope_t *g_reentrant_scope;
static int g_cleanup_log[16];
static size_t g_cleanup_count;

static void cleanup_callback(void *arg)
{
    int *value = arg;
    if (g_cleanup_count < sizeof g_cleanup_log / sizeof g_cleanup_log[0]) {
        g_cleanup_log[g_cleanup_count] = *value;
    }
    g_cleanup_count += 1;
}

static void log_callback(void *arg)
{
    callback_arg_t *entry = arg;
    if (g_log_count < sizeof(g_log) / sizeof(g_log[0])) {
        g_log[g_log_count] = entry->value;
    }
    g_log_count += 1;
}

static void reentrant_callback(void *arg)
{
    callback_arg_t *entry = arg;
    log_callback(entry);
    if (entry->value == 1) {
        static callback_arg_t nested = {.value = 3};
        (void)core_ui_scope_post(g_reentrant_scope, reentrant_callback, &nested);
    }
}

static void destroy_scope_callback(void *arg)
{
    callback_arg_t *entry = arg;
    log_callback(entry);
    core_ui_scope_destroy(entry->scope_to_destroy);
}

static void increment_callback(void *arg)
{
    _Atomic int *counter = arg;
    atomic_fetch_add(counter, 1);
}

static void reset_log(void)
{
    g_log_count = 0;
    for (size_t i = 0; i < sizeof(g_log) / sizeof(g_log[0]); ++i) {
        g_log[i] = 0;
    }
}

static int test_screen_info(void)
{
    const core_ui_screen_info_t *info = core_ui_screen_info();
    TEST_ASSERT(info != NULL);
    TEST_ASSERT(info->width == 466 && info->height == 466);
    TEST_ASSERT(info->safe_x == 43 && info->safe_y == 43);
    TEST_ASSERT(info->safe_w == 380 && info->safe_h == 380);
    TEST_ASSERT(info->round);
    TEST_ASSERT(core_ui_screen_info() == info);
    return 0;
}

static int test_create_post_process_fifo(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    static callback_arg_t args[3] = {{.value = 1}, {.value = 2}, {.value = 3}};
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[0]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[1]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[2]) == ESP_OK);
    TEST_ASSERT(g_log_count == 0);
    TEST_ASSERT(core_ui_scope_post(NULL, log_callback, &args[0])
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_ui_scope_post(scope, NULL, NULL)
                == ESP_ERR_NOMI_VALIDATION);

    fake_ui_port_set_ui_task(false);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(g_log_count == 0);
    fake_ui_port_set_ui_task(true);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_log_count == 3);
    TEST_ASSERT(g_log[0] == 1 && g_log[1] == 2 && g_log[2] == 3);
    core_ui_scope_destroy(scope);
    return 0;
}

static int test_queue_full_and_destroy(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    static callback_arg_t args[CORE_UI_SCOPE_QUEUE_DEPTH];
    for (size_t i = 0; i < CORE_UI_SCOPE_QUEUE_DEPTH; ++i) {
        args[i].value = (int)(i + 1);
        TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[i]) == ESP_OK);
    }
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[0])
                == ESP_ERR_NOMI_QUEUE_FULL);
    TEST_ASSERT(g_log_count == 0);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_log_count == CORE_UI_SCOPE_QUEUE_DEPTH);
    TEST_ASSERT(g_log[0] == 1 && g_log[31] == 32);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[0]) == ESP_OK);
    core_ui_scope_destroy(scope);
    TEST_ASSERT(g_log_count == CORE_UI_SCOPE_QUEUE_DEPTH);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[0])
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_ERR_NOMI_NOT_READY);
    core_ui_scope_destroy(NULL);
    return 0;
}

static int test_reentrant_post_order(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    g_reentrant_scope = scope;
    static callback_arg_t first = {.value = 1};
    static callback_arg_t second = {.value = 2};
    TEST_ASSERT(core_ui_scope_post(scope, reentrant_callback, &first) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, reentrant_callback, &second) == ESP_OK);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_log_count == 3);
    TEST_ASSERT(g_log[0] == 1 && g_log[1] == 2 && g_log[2] == 3);
    core_ui_scope_destroy(scope);
    g_reentrant_scope = NULL;
    return 0;
}

static int test_destroy_from_callback_stops_processing(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    static callback_arg_t first;
    static callback_arg_t second = {.value = 2};
    first.value = 1;
    first.scope_to_destroy = scope;
    TEST_ASSERT(core_ui_scope_post(scope, destroy_scope_callback, &first) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &second) == ESP_OK);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(g_log_count == 1 && g_log[0] == 1);
    return 0;
}

typedef struct {
    core_ui_scope_t *scope;
    _Atomic int *executed;
    _Atomic int *done;
    int repeats;
} poster_arg_t;

static void *poster_main(void *arg)
{
    poster_arg_t *poster = arg;
    for (int i = 0; i < poster->repeats; ++i) {
        esp_err_t error;
        do {
            error = core_ui_scope_post(poster->scope, increment_callback,
                                       poster->executed);
            if (error == ESP_ERR_NOMI_QUEUE_FULL) {
                sched_yield();
            }
        } while (error == ESP_ERR_NOMI_QUEUE_FULL);
        if (error != ESP_OK) {
            atomic_fetch_add(poster->done, 1);
            return NULL;
        }
    }
    atomic_fetch_add(poster->done, 1);
    return poster;
}

static int test_destroyed_handle_not_revived_by_reuse(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *old_handle = core_ui_scope_create();
    TEST_ASSERT(old_handle != NULL);
    core_ui_scope_destroy(old_handle);

    for (int i = 0; i < 16; ++i) {
        core_ui_scope_t *fresh = core_ui_scope_create();
        TEST_ASSERT(fresh != NULL);
        TEST_ASSERT(fresh != old_handle);
        _Atomic int executed = 0;
        TEST_ASSERT(core_ui_scope_post(old_handle, increment_callback, &executed)
                    == ESP_ERR_NOMI_NOT_READY);
        TEST_ASSERT(core_ui_scope_process(old_handle) == ESP_ERR_NOMI_NOT_READY);
        TEST_ASSERT(atomic_load(&executed) == 0);
        TEST_ASSERT(core_ui_scope_post(fresh, increment_callback, &executed)
                    == ESP_OK);
        TEST_ASSERT(core_ui_scope_process(fresh) == ESP_OK);
        TEST_ASSERT(atomic_load(&executed) == 1);
        core_ui_scope_destroy(fresh);
    }
    return 0;
}

static int test_concurrent_posts(void)
{
    reset_log();
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    enum { THREADS = 4, REPEATS = 32, TOTAL = THREADS * REPEATS };
    pthread_t threads[THREADS];
    poster_arg_t args[THREADS];
    _Atomic int executed = 0;
    _Atomic int done = 0;
    for (int i = 0; i < THREADS; ++i) {
        args[i].scope = scope;
        args[i].executed = &executed;
        args[i].done = &done;
        args[i].repeats = REPEATS;
        TEST_ASSERT(pthread_create(&threads[i], NULL, poster_main, &args[i]) == 0);
    }
    for (int guard = 0; guard < 100000 && atomic_load(&done) < THREADS; ++guard) {
        TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
        sched_yield();
    }
    TEST_ASSERT(atomic_load(&done) == THREADS);
    for (int i = 0; i < THREADS; ++i) {
        TEST_ASSERT(pthread_join(threads[i], NULL) == 0);
    }
    for (int guard = 0; guard < 10000 && atomic_load(&executed) < TOTAL; ++guard) {
        TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
        sched_yield();
    }
    TEST_ASSERT(atomic_load(&executed) == TOTAL);
    core_ui_scope_destroy(scope);
    return 0;
}

static int test_scope_cleanup_and_cancel(void)
{
    reset_log();
    g_cleanup_count = 0;
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    static int first = 1;
    static int second = 2;
    TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback, &first)
                == ESP_OK);
    TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback, &first)
                == ESP_ERR_NOMI_CONFLICT);
    TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback, &second)
                == ESP_OK);
    TEST_ASSERT(core_ui_scope_remove_cleanup(scope, cleanup_callback, &first)
                == ESP_OK);
    TEST_ASSERT(core_ui_scope_remove_cleanup(scope, cleanup_callback, &first)
                == ESP_ERR_NOMI_NOT_FOUND);
    static callback_arg_t args[3];
    args[0].value = 1;
    args[1].value = 2;
    args[2].value = 3;
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[0]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[1]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_post(scope, log_callback, &args[2]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_cancel(scope, log_callback, &args[1]) == ESP_OK);
    TEST_ASSERT(core_ui_scope_process(scope) == ESP_OK);
    TEST_ASSERT(g_log_count == 2);
    TEST_ASSERT(g_log[0] == 1 && g_log[1] == 3);
    TEST_ASSERT(g_cleanup_count == 0);
    core_ui_scope_destroy(scope);
    TEST_ASSERT(g_cleanup_count == 1 && g_cleanup_log[0] == 2);
    TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback, &first)
                == ESP_ERR_NOMI_NOT_READY);
    fake_ui_port_set_ui_task(false);
    TEST_ASSERT(core_ui_scope_add_cleanup(NULL, cleanup_callback, &first)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_scope_cleanup_limit(void)
{
    g_cleanup_count = 0;
    fake_ui_port_reset();
    fake_ui_port_set_ui_task(true);
    core_ui_scope_t *scope = core_ui_scope_create();
    TEST_ASSERT(scope != NULL);
    int values[CORE_UI_SCOPE_CLEANUP_MAX + 1];
    for (size_t i = 0; i < CORE_UI_SCOPE_CLEANUP_MAX; ++i) {
        values[i] = (int)i;
        TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback,
                                              &values[i]) == ESP_OK);
    }
    TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup_callback,
                                          &values[CORE_UI_SCOPE_CLEANUP_MAX])
                == ESP_ERR_NOMI_QUEUE_FULL);
    core_ui_scope_destroy(scope);
    TEST_ASSERT(g_cleanup_count == CORE_UI_SCOPE_CLEANUP_MAX);
    for (size_t i = 0; i < CORE_UI_SCOPE_CLEANUP_MAX; ++i) {
        TEST_ASSERT(g_cleanup_log[i] == (int)i);
    }
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_screen_info", test_screen_info},
        {"test_create_post_process_fifo", test_create_post_process_fifo},
        {"test_queue_full_and_destroy", test_queue_full_and_destroy},
        {"test_reentrant_post_order", test_reentrant_post_order},
        {"test_destroy_from_callback_stops_processing",
         test_destroy_from_callback_stops_processing},
        {"test_concurrent_posts", test_concurrent_posts},
        {"test_destroyed_handle_not_revived_by_reuse",
         test_destroyed_handle_not_revived_by_reuse},
        {"test_scope_cleanup_and_cancel", test_scope_cleanup_and_cancel},
        {"test_scope_cleanup_limit", test_scope_cleanup_limit},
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
    printf("OK: test_core_ui_scope\n");
    return 0;
}
