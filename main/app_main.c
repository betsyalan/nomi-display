#include <inttypes.h>
#include <stdbool.h>
#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "nomi/config_internal.h"
#include "nomi/errors.h"
#include "nomi/storage_target.h"

static const char *TAG = "nomi.target";
static uint8_t storage_work_buf[CORE_STORAGE_APP_FILE_MAX];

void nomi_target_selftest_run(void);

static bool test_app_registered(const char *app_id, void *ctx)
{
    (void)ctx;
    static const char *const apps[] = {"today", NULL};
    for (size_t i = 0; apps[i] != NULL; ++i) {
        if (strcmp(apps[i], app_id) == 0) {
            return true;
        }
    }
    return false;
}

void app_main(void)
{
    ESP_LOGI(TAG, "NOMI target boot: core_common=%d", (int)ESP_OK);
    ESP_ERROR_CHECK(core_storage_target_nvs_init());
    ESP_ERROR_CHECK(core_storage_target_data_mount());
    core_storage_config_t storage = {
        .backend = core_storage_target_file_backend(),
        .work_buf = storage_work_buf,
        .work_buf_size = sizeof storage_work_buf,
        .app_registered = test_app_registered,
    };
    ESP_ERROR_CHECK(core_storage_configure(&storage));
    core_config_config_t config = {.nvs = core_storage_target_nvs_backend()};
    ESP_ERROR_CHECK(core_config_configure(&config));
    uint32_t generation = 0;
    ESP_ERROR_CHECK(core_config_get_core_generation(&generation));
    ESP_LOGI(TAG, "NOMI target config generation=%" PRIu32, generation);
    nomi_target_selftest_run();
}
