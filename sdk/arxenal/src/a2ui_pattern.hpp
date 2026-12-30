#pragma once

#include <cstdint>
#include <string>

// The patterns of A2UI's `regex`. It goes through a text once with all that could still match, and never back, so no pattern of an agent can take long, and each means the same as on the other platforms
namespace arx::a2ui {

constexpr int MOST_STEPS = 5000;        // Of a pattern once its counts are written out
constexpr int64_t MOST_WORK = 1000000;  // Of one pattern in one text. 5000 steps at each of 4096 letters would be 20 million

enum class Match { Found, Not, BadPattern, TooMuch };
// `work`: how much may still be done. It is less afterwards by what this took, and one that takes more than there is finds nothing. It counts alike on all platforms, to the last one ("Patterns" in the README of catalogue/a2ui):
//   one for each step that is laid, what looks ahead once for all its copies
//   one for each step that is come to at a place in the text, the end of the pattern too. Forwards only up to the first place where that is come to, and all that is come to there; what looks ahead at all places, from the last
//   at a place with a letter after it, for each letter or class that is come to as many as are written in it. Not where the end was come to
// A pattern that can't be read takes nothing, and one that goes beyond takes what there was
Match look_for(const std::string &pattern, const std::string &text, int64_t &work);

} // namespace arx::a2ui
