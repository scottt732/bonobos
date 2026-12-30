#pragma once

#include <cstdint>
#include <string>

// Latitude and longitude as people write them
namespace arx {

enum class PlaceForm : uint8_t {
    Decimal,            // 52.51630°
    Minutes,            // 52° 30.978′, as on charts
    Seconds,            // 52° 30′ 58.7″, as on maps
};

// This needs only the standard library, not LVGL or the rest of the kit
namespace places {

// One number without its direction, in parts: what doesn't fit rounds up into the next, so that there are never 60 minutes
struct Parts {
    bool negative = false;      // South, or west. Never of what is written as 0
    int degrees = 0, minutes = 0;
    std::string rest{};         // The last part with its digits: all of it, its minutes or its seconds
};
Parts parts_of(double degrees, PlaceForm form);         // About 1 m exact: 5, 3 and 1 digits
// With ° ' " and without a direction, as that is a word of a language
std::string text_of(double degrees, PlaceForm form);
bool is_place(double latitude, double longitude);       // From -90 to 90, and from -180 to 180

} // namespace places

} // namespace arx
