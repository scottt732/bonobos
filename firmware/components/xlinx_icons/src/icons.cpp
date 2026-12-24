// sdks/esp-idf/xlinx/xlinx_icons/src/icons.cpp
#include "xlinx/icons.hpp"

#include <cstring>

namespace xlinx {

#include "icon_names.inc"

constexpr uint32_t FIRST = 0xE000;      // As in tools/icons/make_font.py

bool icon_text(const char *name, char text[4])
{
    uint32_t code = FIRST;
    for (const char *at = NAMES; *at; at += std::strlen(at) + 1, ++code) {
        if (std::strcmp(at, name) == 0) {
            text[0] = static_cast<char>(0xE0 | code >> 12);         // As UTF-8, where each of them has three bytes
            text[1] = static_cast<char>(0x80 | (code >> 6 & 0x3F));
            text[2] = static_cast<char>(0x80 | (code & 0x3F));
            text[3] = 0;
            return true;
        }
    }
    return false;
}

#ifdef ESP_PLATFORM
extern const uint8_t s_start[] asm("_binary_phosphor_bold_ttf_start"), s_end[] asm("_binary_phosphor_bold_ttf_end");

const uint8_t *icon_font(size_t *size)
{
    *size = static_cast<size_t>(s_end - s_start);
    return s_start;
}
#endif

} // namespace xlinx
