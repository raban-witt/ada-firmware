idf_component_register(
    SRCS "main.cpp"
    PRIV_INCLUDE_DIRS ".."
    PRIV_REQUIRES
        maintenance
        ota
        app_update
        esp_app_format
        esp_partition
        esp_http_server
        esp_system
        spi_flash
        freertos
        log
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_23)
