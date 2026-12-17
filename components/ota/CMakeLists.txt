idf_component_register(
    SRCS "src/ota.cpp"
    INCLUDE_DIRS "include"
    REQUIRES esp_common app_update
    PRIV_REQUIRES log
)
