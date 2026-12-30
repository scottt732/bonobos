#pragma once

#include <string>

// A time of the day as text and as hands
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit, and none of it asks what time it is
namespace clocks {

struct Time {
    int hour = 0, minute = 0;
    int second = -1;                // -1: it isn't said
    bool operator==(const Time &other) const { return hour == other.hour && minute == other.minute && second == other.second; }
};
bool parse(const std::string &text, Time &to);      // 10:09 or 10:09:30, from 00:00 to 23:59:59, as ISO 8601 has it. 9:05 is fine as well
int hour_of_twelve(int hour);                       // 0 is 12, and 13 is 1

struct Hands {
    float hour = 0, minute = 0, second = 0;         // Degrees clockwise from the top
};
// The hour hand goes on with the minutes, and the minute hand with the seconds if they are said
Hands hands_of(const Time &time);

} // namespace clocks

} // namespace arx
