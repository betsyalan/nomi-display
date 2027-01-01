idf_component_register(
    SRCS "src/today_model.c" "src/today_settings.c" "src/today_view.c"
         "src/today_app.c"
         "fonts/today_clock_98.c" "fonts/today_seconds_26.c"
         "fonts/today_value_40.c" "fonts/today_value_34.c"
         "fonts/today_value_24.c"
         "fonts/today_value_21.c" "fonts/today_small_20.c"
         "fonts/today_small_16.c" "fonts/today_small_22.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES app_sdk lvgl__lvgl)
