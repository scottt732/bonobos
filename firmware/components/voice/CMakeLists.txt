idf_component_register(
    SRCS "assistant.cpp" "assistant_choice.cpp" "closest.cpp" "neighbors.cpp" "speech_end.cpp" "voice.cpp" "voice_ui.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_fonts app_services board_app esp_timer espressif__cjson ha_link lwip wake_word)
