idf_component_register(
    SRCS "src/weather_parse.c" "src/weather_cache.c" "src/weather_provider.c"
         "src/weather_location.c" "src/weather_service.c" "src/weather_config.c"
         "target/weather_task_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common core_ui
    PRIV_REQUIRES cjson core_net core_config core_storage core_time esp_timer)

target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_config/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_storage/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_ui/private_include")
