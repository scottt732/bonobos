idf_component_register(
    SRCS "app_host.cpp" "chime.cpp" "api.cpp" "package.cpp" "pictures.cpp" "program.cpp" "stores.cpp"
    INCLUDE_DIRS "include"
    REQUIRES brookesia_core
    PRIV_REQUIRES app_fonts app_services board_app bootloader_support control_panel dial esp_http_client esp_mm esp_timer flash_files ha_link mbedtls
        pictures round_ui two_fingers voice xlinx_core xlinx_icons xlinx_link)

target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_SOURCE_DIR}/../sdk")
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)

# What apps may call
set(table "${CMAKE_CURRENT_BINARY_DIR}/exports.cpp")
idf_build_get_property(python PYTHON)
add_custom_command(
    OUTPUT "${table}"
    COMMAND ${python} "${COMPONENT_DIR}/make_exports.py" "${COMPONENT_DIR}/exports.txt" "${table}"
    DEPENDS make_exports.py exports.txt
    VERBATIM)
target_sources(${COMPONENT_LIB} PRIVATE "${table}")
# The table must not be seen as a use of something other than its own name
set_source_files_properties("${table}" PROPERTIES COMPILE_OPTIONS "-Wno-builtin-declaration-mismatch")

# The loader's own memory can't run code: see program.cpp
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_elf_malloc" "-Wl,--wrap=esp_elf_free")
