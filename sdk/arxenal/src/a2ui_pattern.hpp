#pragma once

#include <cstdint>
#include <string>

// The patterns of A2UI's `regex`. It goes through a text once with all that could still match, and never back, so no pattern of an agent can take long, and each means the same as on the other platforms
namespace arx::a2ui {

constexpr int MOST_STEPS = 5000;        // Of a pattern once its counts are written out
constexpr int64_t MOST_WORK = 1000000;  // Of one pattern in one text: steps that are laid or come to, and the parts of each class that is looked at. 5000 at each of 4096 letters would be 20 million

enum class Match { Found, Not, BadPattern, TooMuch };
// `work`: how many steps may still be looked at. It is less afterwards, and once it is used up nothing is found
Match look_for(const std::string &pattern, const std::string &text, int64_t &work);

} // namespace arx::a2ui
