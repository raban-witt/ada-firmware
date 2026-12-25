idf_component_register(
    SRCS "main.cpp"
    PRIV_INCLUDE_DIRS "../../migration"
    PRIV_REQUIRES
        maintenance
        app_update
        esp_app_format
        esp_http_server
        esp_system
        esp_timer
        esp_wifi
        esp_raii
        espnow
        freertos
        light
        light_pwm
        athom_board
        protocol
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_23)
