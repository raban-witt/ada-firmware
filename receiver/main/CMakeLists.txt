idf_component_register(
    SRCS
        "src/main.cpp"
        "src/application.cpp"
        "src/output.cpp"
    PRIV_INCLUDE_DIRS
        "include"
    PRIV_REQUIRES
        animation
        light
        light_pwm
        athom_board
        groups
        esp_driver_gptimer
        esp_timer
        esp_raii
        maintenance
        ota
        protocol
        espnow
        esp_hw_support
        esp_netif
        nvs_flash
        log
)

if(ADA_RECEIVER_BOARD STREQUAL "athom")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ADA_RECEIVER_ATHOM=1)
endif()
