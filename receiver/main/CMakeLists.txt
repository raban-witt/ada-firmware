idf_component_register(
    SRCS
        "src/application.cpp"
        "src/output.cpp"
    PRIV_INCLUDE_DIRS
        "include"
    PRIV_REQUIRES
        animation
        timing
        light
        light_pwm
        athom_board
        groups
        esp_driver_gptimer
        esp_timer
        app_update
        esp_app_format
        esp_http_server
        esp_system
        freertos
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
    target_sources(${COMPONENT_LIB} PRIVATE "src/athom_main.cpp")
    target_include_directories(${COMPONENT_LIB} PRIVATE "../../migration")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ADA_RECEIVER_ATHOM=1)
else()
    target_sources(${COMPONENT_LIB} PRIVATE "src/main.cpp")
endif()
