idf_component_register(
    SRCS "wallpaper.cpp"
    INCLUDE_DIRS "include"
    REQUIRES lvgl
    PRIV_REQUIRES board_app card_files os_config pictures)
