#pragma once

#include <string>
#include <vector>
#include "theme.hpp"

// Measuring and breaking text, with nothing but the font
namespace arx {

int text_width(const Face &face, const char *text, size_t length);
inline int text_width(const Face &face, const std::string &text) { return text_width(face, text.data(), text.size()); }

// The text, or as much of it as fits
std::string fit_text(const Face &face, const std::string &text, int width, TextRules::Cut cut = TextRules::Cut::Dots);
int texts_cut();                                        // How many were cut so far, for a test that looks for what nobody can read
// Broken at spaces, and inside words that are too long. The last line is cut if there would be more.
// `of_value`: an address has no spaces, so it is broken after one of its signs, as : and . are, and not in the middle of a number
constexpr const char *BREAKS_AFTER = ":./-,;";       // A value without spaces goes on in the next line after one of these
std::vector<std::string> wrap_text(const Face &face, const std::string &text, int width, int max_lines, bool of_value = false);

// ASCII only; other letters stay as they are
std::string capitals(const std::string &text);

// As many digits after the point as the step has: 0.5 gives 21.5. Rounded as units::rounded() does
std::string number_text(float value, float step, const std::string &unit = {});
// The unit with what stands before it: a space, unless it begins with %, ° or a prime (′ and ″). So 50% and 21°C, but 5 min and 38 µT
std::string unit_after(const std::string &unit);

// Next character of UTF-8 text, or U+FFFD for what isn't. Moves `at` on, always.
uint32_t next_letter(const char *text, size_t length, size_t &at);

} // namespace arx
