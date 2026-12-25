idf_component_register(
    SRCS
        "src/main.cpp"
        "src/radio.cpp"
    PRIV_INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_raii
        espnow
        protocol
        esp_timer
        esp_netif
        nvs_flash
        freertos
        log
)
