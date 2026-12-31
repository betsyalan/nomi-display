idf_component_register(
    SRCS "src/weather_parse.c" "src/weather_cache.c" "src/weather_provider.c"
         "src/weather_service.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common core_ui
    PRIV_REQUIRES cjson core_net)
