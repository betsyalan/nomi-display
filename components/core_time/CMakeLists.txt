idf_component_register(
    SRCS "src/time_calc.c" "src/time_lunar.c" "src/time_service.c"
         "src/time_sync_gate.c" "src/time_config.c" "target/time_port_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common core_config
    PRIV_REQUIRES core_storage esp_timer lwip)

target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_config/private_include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_storage/private_include")
