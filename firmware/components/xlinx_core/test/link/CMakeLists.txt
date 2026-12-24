# sdks/esp-idf/xlinx/xlinx_core/test/link/CMakeLists.txt, for ESP-IDF's "linux" target. run.sh passes CORE and MQTT.
cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS "${CORE}" "${MQTT}")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(link)
