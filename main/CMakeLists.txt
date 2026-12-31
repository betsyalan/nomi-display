idf_component_register(
    SRCS "app_main.c" "target_selftest.c"
    INCLUDE_DIRS ""
    PRIV_REQUIRES core_storage core_config core_common nvs_flash fatfs cjson)

target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_storage/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/core_config/private_include")
