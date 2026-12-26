idf_component_register(
    SRCS "src/input.cpp" "src/dials.cpp" "src/protocol.cpp" "src/link_state.cpp" "src/controls.cpp" "src/link.cpp" "src/trouble.cpp" "src/troubles.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp-tls esp_netif esp_timer mbedtls)
