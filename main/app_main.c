#include "esp_log.h"
#include "esp_system.h"
#include "nomi/errors.h"

static const char *TAG = "nomi.target";

void app_main(void)
{
    ESP_LOGI(TAG, "NOMI target boot: core_common=%d", (int)ESP_OK);
}
