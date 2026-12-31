idf_component_register(
    SRCS "src/app_sdk.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common core_config core_storage core_ui core_time core_weather)
