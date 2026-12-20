idf_component_register(
    SRCS "control_panel.cpp" "glass.cpp" "level_ring.cpp"
    INCLUDE_DIRS "include"
    REQUIRES lvgl__lvgl
    PRIV_REQUIRES app_fonts app_services board_app dial esp_timer os_config round_ui voice)
