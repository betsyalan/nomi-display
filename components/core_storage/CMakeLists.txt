idf_component_register(
    SRCS
        "src/storage_nvs.c"
        "src/storage_managed_file.c"
        "src/storage_path.c"
        "src/storage_app_api.c"
        "src/storage_weather_cache.c"
        "target/nvs_target.c"
        "target/storage_target.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common
    PRIV_REQUIRES nvs_flash fatfs wear_levelling esp_partition)
