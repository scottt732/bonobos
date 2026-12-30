# add_subdirectory() this in a project that has a target called lvgl, and link arxenal. Or put this directory, called arxenal,
# among the components of an ESP-IDF project. Then: #include "arxenal/arxenal.hpp"
file(GLOB arx_sources "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
if(ESP_PLATFORM)
    idf_component_register(SRCS ${arx_sources} REQUIRES lvgl)
    set(arx ${COMPONENT_LIB})
else()
    set(arx arxenal)
    add_library(arxenal STATIC ${arx_sources})
    target_link_libraries(arxenal PUBLIC lvgl)
endif()
target_compile_features(${arx} PUBLIC cxx_std_17)

# The headers are arxenal/... for those who use them, whatever this directory is called
file(GLOB arx_headers "${CMAKE_CURRENT_LIST_DIR}/*.hpp")
foreach(header ${arx_headers})
    get_filename_component(name "${header}" NAME)
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/include/arxenal/${name}" CONTENT "#include \"${header}\"\n" @ONLY)
endforeach()
target_include_directories(${arx} PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/include")
