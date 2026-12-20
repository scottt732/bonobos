idf_component_register(
    SRCS "home_screen.cpp"
    INCLUDE_DIRS "include"
    REQUIRES brookesia_core
    PRIV_REQUIRES app_host board_app market os_config round_ui)
