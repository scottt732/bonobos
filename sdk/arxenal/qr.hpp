#pragma once

#include <cstdint>
#include <string>
#include <vector>

// QR codes, as ISO/IEC 18004 describes them
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit. A text goes in as its bytes, whatever they are, into one of
// the ten smallest sizes. Left out: the larger ones, the modes that pack digits, capitals and Kanji closer, saying which character set
// it is (readers take it for UTF-8), Micro QR codes, and a text over several codes.
namespace qr {

enum class Level : uint8_t { Low, Medium, Quartile, High };     // How much of it may be unreadable: about 7, 15, 25 and 30 percent
constexpr int LARGEST = 10;             // Version 10 is 57 dots wide

struct Code {
    int version = 0;                    // From 1. 0: there is none
    int size = 0;                       // Dots at a side, without the four that have to stay empty around it
    int mask = 0;                       // Which of the eight patterns lies over it
    std::vector<uint8_t> dots{};        // Row by row, 1 for a dark one
    bool at(int x, int y) const { return x >= 0 && y >= 0 && x < size && y < size && dots[static_cast<size_t>(y * size + x)]; }
};

int most_bytes(int version, Level level);       // That fit
// False, and nothing changed, if it is too long for the largest. The smallest that it fits into, unless `version` asks for one. The
// mask is the one that the standard's rules find best, unless there is one: the lowest number of equal ones
bool encode(const std::string &text, Level level, Code &to, int version = 0, int mask = -1);

// The parts that the standard has examples of
std::vector<uint8_t> correction(const std::vector<uint8_t> &data, int count);  // Reed-Solomon, over the field of 0x11D
int format_bits(Level level, int mask);         // 15 of them
int version_bits(int version);                  // 18, from version 7 on

} // namespace qr

} // namespace arx
