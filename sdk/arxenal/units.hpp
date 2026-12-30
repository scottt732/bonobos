#pragma once

#include <string>

// Numbers in one unit and in another
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit
struct Unit {
    std::string label{};            // Such as °F
    std::string id{};               // Made from the label if left out, or item-2
    float factor = 1;               // One of these is so many of the first unit
    float offset = 0;               // And nothing of these is so much of it: °F has 0.5555556 and -17.77778 beside °C
    float step = 0;                 // How far a step goes in this one. 0: as far as the component's
};

namespace units {

double meant(float number);                         // The decimal number that somebody wrote: 0.1 and not 0.100000001490116. What isn't a number is 0
float to_base(float value, const Unit &unit);       // In the first unit
float from_base(float value, const Unit &unit);
// So many steps from there. From between two steps the first goes to the nearest one on that side: from 20.4 one up is 21, and one down 20
float stepped(float value, float step, int steps);

// To a whole number of steps, and from the middle between two away from 0: 2.5 is 3, and -2.5 is -3. The middle is that of the decimal numbers that were meant, and not of
// the floats that stand for them: 273.15 to a tenth is 273.2, though as a float it is a little less. Everything that the kit writes or counts goes by this
float rounded(float value, float step);
// How many digits after the point a step has: 2 for 0.05, 3 for 0.001. The fewest with which it is exact, up to 6. One that isn't exact with any, such as a third, has 3
int digits_of(float step);

} // namespace units

} // namespace arx
