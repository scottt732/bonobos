# For devices without BonobOS: put this directory, called kit, among the components of an ESP-IDF project, or
# add_subdirectory() it in any project that has a target called lvgl. Then: #include "kit/kit.hpp"
file(GLOB kit_sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
if(ESP_PLATFORM)
    idf_component_register(SRCS ${kit_sources} INCLUDE_DIRS ".." REQUIRES lvgl)
else()
    add_library(kit STATIC ${kit_sources})
    target_include_directories(kit PUBLIC "${CMAKE_CURRENT_LIST_DIR}/..")
    target_compile_features(kit PUBLIC cxx_std_17)
    target_link_libraries(kit PUBLIC lvgl)
endif()
