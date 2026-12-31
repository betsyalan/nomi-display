#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nomi/ui_port.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_ui_task;

void core_ui_port_lock(void)
{
    portENTER_CRITICAL(&s_lock);
}

void core_ui_port_unlock(void)
{
    portEXIT_CRITICAL(&s_lock);
}

bool core_ui_port_is_ui_task(void)
{
    return s_ui_task != NULL && xTaskGetCurrentTaskHandle() == s_ui_task;
}

void core_ui_port_bind_ui_task(void)
{
    s_ui_task = xTaskGetCurrentTaskHandle();
}
