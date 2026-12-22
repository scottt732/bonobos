# What xlinx is told about the device's screen and controls is part of the board
idf_component_register(
    SRCS "xlinx_link.cpp" "xlinx_settings.cpp"
    INCLUDE_DIRS "include" "."
    REQUIRES xlinx_core
    PRIV_REQUIRES esp_hw_support os_config
    EMBED_TXTFILES "${CMAKE_SOURCE_DIR}/boards/${BOARD}/xlinx.json")
