idf_component_register(
    SRCS "src/ui_scope.c" "src/ui_screen.c" "src/ui_theme_table.c"
         "src/ui_theme.c" "src/ui_widgets.c"
         "fonts/nomi_font_caption_14.c" "fonts/nomi_font_body_16.c"
         "fonts/nomi_font_label_bold_16.c" "fonts/nomi_font_title_22.c"
         "fonts/nomi_font_h1_36.c"
         "target/ui_port_esp.c"
         "target/ui_display_esp.c" "target/ui_touch_esp.c" "target/ui_task_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common
    PRIV_REQUIRES core_board esp_lcd esp_timer esp_driver_i2c esp_driver_spi esp_driver_gpio
                  lvgl__lvgl esp_lcd_co5300 esp_lcd_touch_cst9217)
