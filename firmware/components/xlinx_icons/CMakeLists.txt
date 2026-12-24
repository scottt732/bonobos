# sdks/esp-idf/xlinx/xlinx_icons/CMakeLists.txt
# The icons that apps name, as a font of 300 KB or so. For a device with room for them; without it the words are drawn.
idf_component_register(SRCS "src/icons.cpp" INCLUDE_DIRS "include" EMBED_FILES "phosphor-bold.ttf")
