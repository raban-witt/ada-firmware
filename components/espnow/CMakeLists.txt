idf_component_register(
    SRCS "src/espnow.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_common esp_wifi protocol
    PRIV_REQUIRES esp_event
)
