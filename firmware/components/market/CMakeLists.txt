idf_component_register(
    SRCS "Market.cpp" "catalog.cpp" "assets/icon.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES brookesia_core
    PRIV_REQUIRES app_fonts app_host app_services dial esp_timer flash_files github host_link mbedtls os_config round_ui)
