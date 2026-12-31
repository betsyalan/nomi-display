#include <pthread.h>
#include <stdbool.h>

#include "fake_ui_port.h"
#include "nomi/ui_port.h"

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static bool s_is_ui_task;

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
}

void fake_ui_port_set_ui_task(bool is_ui_task)
{
    s_is_ui_task = is_ui_task;
}
