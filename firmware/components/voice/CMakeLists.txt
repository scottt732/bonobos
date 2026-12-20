idf_component_register(
    SRCS "speech_end.cpp" "voice.cpp" "voice_ui.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_fonts app_services board_app esp_timer ha_link wake_word)
