if(ADA_ATHOM_TEST)
    set(CONTROLLER_SOURCE "src/athom_test.cpp")
else()
    set(CONTROLLER_SOURCE "src/main.cpp")
endif()

idf_component_register(
    SRCS
        "${CONTROLLER_SOURCE}"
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
