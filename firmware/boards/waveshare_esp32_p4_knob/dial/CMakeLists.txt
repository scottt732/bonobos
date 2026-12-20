idf_component_register(
    SRCS "dial_service.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_services board_app esp_board_manager esp_driver_gpio esp_timer)
