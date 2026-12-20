idf_component_register(
    SRCS "flash_files.cpp"
    INCLUDE_DIRS "include")

# The first contents of the `apps` partition. `tools/bonobos.py` installs them; plain `flash`
# and Wi-Fi updates leave that partition alone, because installed apps will live there too.
set(stage "${CMAKE_BINARY_DIR}/apps_files")
file(REMOVE_RECURSE "${stage}")
idf_component_get_property(fonts_dir 78__xiaozhi-fonts COMPONENT_DIR)
configure_file("${fonts_dir}/cbin/font_noto_sans_common_20_4.bin" "${stage}/fonts/text_20.bin" COPYONLY)
file(GLOB ofl_fonts CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/fonts/*.ttf")
file(COPY ${ofl_fonts} DESTINATION "${stage}/fonts")

file(COPY "${CMAKE_CURRENT_LIST_DIR}/../wake_word/words/" DESTINATION "${stage}/wakewords")

file(COPY "${CMAKE_CURRENT_LIST_DIR}/licenses" DESTINATION "${stage}")
idf_component_get_property(lvgl_dir lvgl__lvgl COMPONENT_DIR)
configure_file("${lvgl_dir}/scripts/built_in_font/font_license/FontAwesome5/LICENSE.txt"
               "${stage}/licenses/fonts/Font Awesome.txt" COPYONLY)
get_filename_component(PROJECT_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
include("${CMAKE_CURRENT_LIST_DIR}/software_licenses.cmake")
copy_software_licenses("${stage}/licenses/software")

littlefs_create_partition_image(apps "${stage}")
