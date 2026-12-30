# Makes build/sdk, which has everything to build apps without ESP-IDF, and builds the apps in apps/ with it.
set(sdk_source "${CMAKE_CURRENT_LIST_DIR}")
set(sdk "${CMAKE_BINARY_DIR}/sdk")
idf_build_get_property(python PYTHON)
idf_build_get_property(config_dir CONFIG_DIR)
idf_component_get_property(lvgl lvgl__lvgl COMPONENT_LIB)

add_library(sdk_probe OBJECT "${sdk_source}/probe.cpp")
idf_component_get_property(cjson espressif__cjson COMPONENT_LIB)
target_link_libraries(sdk_probe PRIVATE ${lvgl} ${cjson})
target_include_directories(sdk_probe PRIVATE "${sdk_source}" "${config_dir}")
target_compile_definitions(sdk_probe PRIVATE ESP_PLATFORM)
target_compile_options(sdk_probe PRIVATE -std=gnu++23 -fno-exceptions -fno-rtti -Wno-unused-parameter)

file(GLOB sdk_files CONFIGURE_DEPENDS "${sdk_source}/*.*" "${sdk_source}/private/*" "${sdk_source}/arxenal/*.*" "${sdk_source}/arxenal/VERSION"
     "${sdk_source}/arxenal/src/*")
set(exports "${CMAKE_SOURCE_DIR}/components/app_host/exports.txt")
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/sdk.built"
    COMMAND ${python} "${sdk_source}/make_sdk.py" --build "${CMAKE_BINARY_DIR}" --out "${sdk}" --exports "${exports}"
            --tools "$ENV{IDF_PATH}/tools/tools.json"
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/sdk.built"
    DEPENDS sdk_probe ${sdk_files} "${exports}" "${CMAKE_SOURCE_DIR}/../tools/bonobos.py"
    COMMENT "Making the app SDK"
    VERBATIM)

file(GLOB_RECURSE app_files CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/../apps/*")
set(key "${CMAKE_SOURCE_DIR}/${CONFIG_SECURE_BOOT_SIGNING_KEY}")
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/apps.built"
    COMMAND ${python} "${sdk}/store.py" --root "${CMAKE_SOURCE_DIR}/.." build --key "${key}" --out "${CMAKE_BINARY_DIR}/apps"
            --compiler "${CMAKE_CXX_COMPILER}"
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/apps.built"
    DEPENDS "${CMAKE_BINARY_DIR}/sdk.built" ${app_files} "${key}"
    COMMENT "Building the apps that come with BonobOS"
    VERBATIM)
add_custom_target(apps ALL DEPENDS "${CMAKE_BINARY_DIR}/apps.built")
