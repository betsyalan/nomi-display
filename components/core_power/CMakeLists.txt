idf_component_register(
    SRCS "src/power_service.c" "target/power_port_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common core_board
    PRIV_REQUIRES esp_driver_i2c esp_system)
