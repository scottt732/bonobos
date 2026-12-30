idf_component_register(
    SRCS "frames.cpp" "host_link.cpp" "keys.cpp" "last_words.cpp" "log_keeper.cpp" "notice.cpp" "session.cpp" "tether.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_fonts app_host app_services board_app dial esp_app_format esp_driver_uart esp_netif esp_rom esp_timer flash_files
                  lwip mbedtls nvs_flash os_config updater xlinx_link)
