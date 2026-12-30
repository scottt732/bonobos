#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Colours along a line
namespace arx {

// This needs only colour_math.hpp, not LVGL or the rest of the kit
namespace gradient {

struct Stop {
    float at = 0;                               // 0 to 1
    uint32_t rgba = 0x000000FF;
    bool operator==(const Stop &other) const { return at == other.at && rgba == other.rgba; }
};
constexpr int LEAST = 2, MOST = 8;

// "#ff0000 0%, #0000ff 100%": from 2 to 8 colours as colour::parse() reads them, each with its place, in order. Without any places they are
// at equal distances. Returns false for anything else, and then changes nothing
bool parse(const std::string &text, std::vector<Stop> &to);
std::string text(const std::vector<Stop> &stops, bool alpha);
uint32_t at(const std::vector<Stop> &stops, float share);       // Each channel goes straight from one to the next, alpha too
Stop between(const std::vector<Stop> &stops);                   // In the middle of the widest gap, in the colour that is there. The first of equal ones

} // namespace gradient

} // namespace arx
