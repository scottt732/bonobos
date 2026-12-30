#pragma once

#include <climits>
#include <cmath>
#include <cstdint>
#include <string>

// Numbers that become whole ones, and whole numbers that become text
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit

// To the nearest whole number. What isn't a number is 0, and what is beyond an int is its end: a cast or lroundf() may give anything for those, and another chip another thing
inline int to_whole(double number)
{
    const double near = std::round(number);
    return std::isnan(near) ? 0 : near >= INT_MAX ? INT_MAX : near <= INT_MIN ? INT_MIN : static_cast<int>(near);
}

inline int to_whole(float number)
{
    const float near = std::round(number);
    return std::isnan(near) ? 0 : near >= 2147483648.0f ? INT_MAX : near <= -2147483648.0f ? INT_MIN : static_cast<int>(near);
}
inline int to_whole(int number) { return number; }

// Between two others. What isn't a number is `otherwise`, and not one of the ends
inline float within(float low, float number, float high, float otherwise)
{
    return std::isfinite(number) ? number < low ? low : number > high ? high : number : otherwise;
}

// With zeros before it up to so many digits. Small C libraries leave "%lld" out of their printf
inline std::string digits(int64_t number, int least = 1)
{
    uint64_t rest = number < 0 ? 0 - static_cast<uint64_t>(number) : static_cast<uint64_t>(number);
    std::string text;
    for (; rest || static_cast<int>(text.size()) < least; rest /= 10) {
        text.insert(text.begin(), static_cast<char>('0' + rest % 10));
    }
    return (number < 0 ? "-" : "") + text;
}

} // namespace arx
