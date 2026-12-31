#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "fake_ui_port.h"
#include "nomi/ui_internal.h"
#include "nomi/ui_port.h"

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static bool s_is_ui_task;
static int s_root_create_count;
static int s_root_destroy_count;
static bool s_root_create_fail;
static uintptr_t s_next_root_token = 0x1000u;
static lv_obj_t *s_last_root;

void core_ui_port_lock(void)
{
    pthread_mutex_lock(&s_lock);
}

void core_ui_port_unlock(void)
{
    pthread_mutex_unlock(&s_lock);
}

bool core_ui_port_is_ui_task(void)
{
    return s_is_ui_task;
}

void core_ui_port_bind_ui_task(void)
{
    s_is_ui_task = true;
}

void fake_ui_port_reset(void)
{
    s_is_ui_task = false;
    s_root_create_count = 0;
    s_root_destroy_count = 0;
    s_root_create_fail = false;
    s_next_root_token = 0x1000u;
    s_last_root = NULL;
}

void fake_ui_port_set_ui_task(bool is_ui_task)
{
    s_is_ui_task = is_ui_task;
}

void fake_ui_port_set_root_create_fail(bool fail)
{
    s_root_create_fail = fail;
}

int fake_ui_port_root_create_count(void)
{
    return s_root_create_count;
}

int fake_ui_port_root_destroy_count(void)
{
    return s_root_destroy_count;
}

lv_obj_t *fake_ui_port_last_root(void)
{
    return s_last_root;
}

lv_obj_t *core_ui_root_create(void)
{
    s_root_create_count += 1;
    if (s_root_create_fail) {
        return NULL;
    }
    s_last_root = (lv_obj_t *)(uintptr_t)s_next_root_token;
    s_next_root_token += 16u;
    return s_last_root;
}

void core_ui_root_destroy(lv_obj_t *root)
{
    if (root != NULL) {
        s_root_destroy_count += 1;
    }
}
