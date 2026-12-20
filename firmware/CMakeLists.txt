# For more information about build system see
# https://docs.espressif.com/projects/esp-idf/en/latest/api-guides/build-system.html
# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

# A board is a folder in boards/ with its settings and the components board_app and dial
set(BOARD "waveshare_esp32_p4_knob" CACHE STRING "Folder in boards/")
set(board_dir "${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD}")
if(NOT EXISTS "${board_dir}/sdkconfig.board")
    message(FATAL_ERROR "There is no boards/${BOARD}")
endif()
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults;${board_dir}/sdkconfig.board")
set(EXTRA_COMPONENT_DIRS "${board_dir}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(bonobos)

# Keep esp-boost 0.3.x on C++23 until its Proto sources support C++26.
idf_component_get_property(ESP_BOOST_LIB espressif__esp-boost COMPONENT_LIB)
target_compile_options(${ESP_BOOST_LIB} PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++23>"
)

# Bluedroid's bt_types.h trips GCC's stringop-truncation check at -O2; keep it a warning.
idf_component_get_property(BT_LIB bt COMPONENT_LIB)
target_compile_options(${BT_LIB} PRIVATE "-Wno-error=stringop-truncation")

# What app developers need, and the apps that come with BonobOS
include("${CMAKE_CURRENT_LIST_DIR}/../sdk/sdk.cmake")
