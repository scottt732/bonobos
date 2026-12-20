idf_component_register(
    SRCS "ha_link.cpp" "ha_session.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer esp_wifi lwip)
