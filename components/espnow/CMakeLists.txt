idf_component_register(
    SRCS "src/espnow.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi
    PRIV_REQUIRES esp_common esp_event
)
