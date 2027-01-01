idf_component_register(
    SRCS "app_main.c" "app_registry.c"
         "app_shell/src/app_shell.c" "app_shell/src/app_registry.c"
         "app_shell/src/shell_ui.c" "app_shell/src/shell_control.c"
    INCLUDE_DIRS ""
    PRIV_REQUIRES core_storage core_config core_time core_net core_weather core_ui core_common app_sdk
                  nvs_flash fatfs cjson today core_power lvgl__lvgl esp_timer)

target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/app_shell/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/app_sdk/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_ui/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_storage/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_config/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_time/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_net/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_weather/private_include")
