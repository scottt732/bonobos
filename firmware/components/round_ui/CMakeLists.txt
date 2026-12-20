idf_component_register(
    SRCS "round_ui.cpp"
    INCLUDE_DIRS "include"
    REQUIRES board_app lvgl__lvgl
    PRIV_REQUIRES app_fonts)
