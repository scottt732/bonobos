idf_component_register(
    SRCS "github.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_http_client esp_timer mbedtls nvs_flash)
