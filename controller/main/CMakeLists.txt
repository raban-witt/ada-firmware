idf_component_register(
    SRCS
        "src/main.cpp"
        "src/hardware.cpp"
        "src/session.cpp"
        "src/midi.cpp"
    PRIV_INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_raii
        espnow
        protocol
        timing
        esp_driver_usb_serial_jtag
        esp_netif
        nvs_flash
        freertos
        log
)
