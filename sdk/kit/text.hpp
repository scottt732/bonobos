#pragma once

#include <string>
#include <vector>
#include "theme.hpp"

// Measuring and breaking text, with nothing but the font
namespace kit {

int text_width(const Face &face, const char *text, size_t length);
inline int text_width(const Face &face, const std::string &text) { return text_width(face, text.data(), text.size()); }

// The text, or as much of it as fits
std::string fit_text(const Face &face, const std::string &text, int width, TextRules::Cut cut = TextRules::Cut::Dots);
// Broken at spaces, and inside words that are too long. The last line is cut if there would be more.
std::vector<std::string> wrap_text(const Face &face, const std::string &text, int width, int max_lines);

// ASCII only; other letters stay as they are
std::string capitals(const std::string &text);

// As many digits after the point as the step has: 0.5 gives 21.5
std::string number_text(float value, float step, const std::string &unit = {});

// Next character of UTF-8 text, or U+FFFD for what isn't. Moves `at` on, always.
uint32_t next_letter(const char *text, size_t length, size_t &at);

} // namespace kit
