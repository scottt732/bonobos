idf_component_register(
    SRCS "src/input.cpp" "src/protocol.cpp" "src/link_state.cpp" "src/link.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer mbedtls)
