// sdks/esp-idf/xlinx/xlinx_icons/include/xlinx/icons.hpp
#pragma once

#include <cstddef>
#include <cstdint>

namespace xlinx {

// What to write in the font for an icon, by its name in protocol/icons.json. False for any other name.
bool icon_text(const char *name, char text[4]);

#ifdef ESP_PLATFORM
// The font, for lv_tiny_ttf_create_data(). Phosphor Icons, bold: show Phosphor.txt where the device lists its licences.
const uint8_t *icon_font(size_t *size);
#endif

} // namespace xlinx
