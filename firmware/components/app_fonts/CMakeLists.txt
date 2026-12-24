idf_component_register(
    SRCS "app_fonts.cpp"
    INCLUDE_DIRS "include"
    REQUIRES card_files lvgl
    PRIV_REQUIRES board_app esp_timer flash_files os_config xlinx_icons)
