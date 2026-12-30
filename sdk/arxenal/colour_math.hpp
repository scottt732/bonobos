#pragma once

#include <cstdint>
#include <string>

// Colours as numbers and text
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit. A colour is 0xRRGGBB, as everywhere in the kit, and
// 0xRRGGBBAA where it has an alpha channel. Then its name says so: `rgba`.
namespace colour {

// How one is written. The short ones have each digit once instead of twice: #fa0 is #ffaa00.
enum class Form : uint8_t { Rgb, Rgba, RrGgBb, RrGgBbAa };

// "#fa0", "#fa08", "#ffaa00" or "#ffaa0088", also without the # and in capitals. No spaces. Returns false for anything else, and
// then changes nothing. Without an alpha channel it is opaque.
bool parse(const std::string &text, uint32_t &rgba, Form *form = nullptr);
bool has_alpha(Form form);
// In small letters, with a #. What a form has no room for gets a longer one, so parsing it again always gives the same colour.
std::string text(uint32_t rgba, Form form);
std::string rgb_text(uint32_t rgb);             // "#ffaa00"
std::string rgba_text(uint32_t rgba);           // "#ffaa00ff"

inline uint32_t rgb_of(uint32_t rgba) { return rgba >> 8; }
inline int alpha_of(uint32_t rgba) { return static_cast<int>(rgba & 255); }        // 0 is clear, 255 opaque
inline uint32_t with_alpha(uint32_t rgb, int alpha) { return rgb << 8 | static_cast<uint32_t>(alpha); }
int percent_of(int alpha);                      // 0 to 255 as 0 to 100, to the nearest
int alpha_at(int percent);                      // And back. The same percent comes of it

// Hue from 0 up to 360, which is 0 again. The others from 0 to 1. A grey has hue 0, and no saturation.
struct Hsv {
    float h = 0, s = 0, v = 0;
};
struct Hsl {
    float h = 0, s = 0, l = 0;
};
Hsv to_hsv(uint32_t rgb);
Hsl to_hsl(uint32_t rgb);
uint32_t from_hsv(const Hsv &color);
uint32_t from_hsl(const Hsl &color);

uint32_t over(uint32_t rgba, uint32_t ground);  // What is seen of it on an opaque ground
uint32_t ink_on(uint32_t rgb);                  // Black or white, whichever reads better on it

} // namespace colour

} // namespace arx
