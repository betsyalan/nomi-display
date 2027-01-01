idf_component_register(
    SRCS "src/board_i2c.c"
    INCLUDE_DIRS "include"
    REQUIRES core_common esp_driver_i2c esp_driver_gpio)
