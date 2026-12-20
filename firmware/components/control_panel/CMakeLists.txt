idf_component_register(
    SRCS "control_panel.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_fonts app_services board_app dial os_config round_ui voice)
