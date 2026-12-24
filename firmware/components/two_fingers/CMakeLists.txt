idf_component_register(
    SRCS "src/two_fingers_service.cpp"
    INCLUDE_DIRS "include"
    REQUIRES lvgl__lvgl
    PRIV_REQUIRES board_app dial esp_timer)
