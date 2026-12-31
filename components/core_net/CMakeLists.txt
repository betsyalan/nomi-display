idf_component_register(
    SRCS "src/net_validate.c" "src/net_service.c" "src/net_http.c"
         "target/net_wifi_esp.c" "target/net_http_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common
    PRIV_REQUIRES esp_wifi esp_netif esp_event esp_timer esp_http_client
                  mbedtls lwip nvs_flash)
