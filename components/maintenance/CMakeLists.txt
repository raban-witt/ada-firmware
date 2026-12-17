idf_component_register(
    SRCS
        "src/maintenance.cpp"
        "src/power_cycle.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES
        ota
        esp_system
        freertos
        nvs_flash
        esp_http_server
        esp_app_format
        app_update
        esp_wifi
        esp_event
        esp_netif
        esp_hw_support
        log
)
