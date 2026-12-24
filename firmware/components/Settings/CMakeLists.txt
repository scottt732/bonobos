set(PROJ_SRC ${CMAKE_CURRENT_LIST_DIR})

file(GLOB_RECURSE PROJ_SRCS_C ${PROJ_SRC}/*.c)
file(GLOB_RECURSE PROJ_SRCS_CPP ${PROJ_SRC}/*.cpp)
list(FILTER PROJ_SRCS_CPP EXCLUDE REGEX "/test/")

idf_component_register(
    SRCS  ${PROJ_SRCS_C} ${PROJ_SRCS_CPP}
    INCLUDE_DIRS ${PROJ_SRC}
    REQUIRES board_app app_services control_panel round_ui
    PRIV_REQUIRES app_fonts dial esp_app_format esp_psram ha_link host_link licenses os_config releases spi_flash voice wake_word wallpaper
        xlinx_core xlinx_link
)

set_source_files_properties(
    ${PROJ_SRCS_CPP}
    PROPERTIES
        COMPILE_FLAGS "-Wno-missing-field-initializers"
)
