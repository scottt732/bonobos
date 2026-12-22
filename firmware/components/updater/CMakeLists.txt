idf_component_register(
    SRCS "updater.cpp" "board.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    PRIV_REQUIRES app_update bootloader_support esp_app_format)

target_compile_definitions(${COMPONENT_LIB} PRIVATE BONOBOS_BOARD="${BOARD}")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u custom_app_desc")
