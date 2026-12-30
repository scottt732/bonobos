#pragma once

#include <optional>

// What follows from what a barometer, a thermometer and a hygrometer say
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit. Metres, hPa, °C, percent and m/s. Outside of the range that a formula was made for, and
// for what isn't a number, there is nothing: std::nullopt
namespace air {

constexpr float STANDARD = 1013.25f;            // hPa at sea level in the standard atmosphere

// How high it is where this pressure is, if it is `reference` at sea level: the barometric formula of the International Standard Atmosphere (ISO 2533, and
// the same in the U.S. Standard Atmosphere, 1976) for its lowest layer, which ends at 11000 m. That it goes
// down to -610 m is a limit of this kit. As every altimeter it takes the air for standard air
std::optional<float> altitude(float pressure, float reference = STANDARD);
std::optional<float> pressure_at(float altitude, float reference = STANDARD);
// What the pressure would be at sea level, if it is this one so high up. What an altimeter is set to so that it shows that height
std::optional<float> at_sea_level(float pressure, float altitude);

// Magnus' formula with the coefficients that Alduchov and Eskridge found for water from -40 to 50 °C (Improved Magnus Form Approximation of Saturation Vapor Pressure, 1996):
// 17.625 and 243.04. Lawrence (2005) recommends them, too; one of them is misprinted there and was corrected later. Above 0 percent
std::optional<float> dew_point(float temperature, float humidity);
// How hot it feels, as the U.S. National Weather Service works it out: a simple formula, averaged with the temperature, and if that gives 80 °F (26.7 °C) or more the
// regression of Rothfusz (1990) in its place, with what the service takes off in air below 13 percent and adds above 85 percent. The service names no ends for it, only that the
// regression isn't valid far beyond what it was made from. So those here are this kit's: from 10 °C, where the wind chill ends, to 48.9 °C (120 °F). Its chart goes from 80 to 110 °F
// and from 40 percent on
std::optional<float> heat_index(float temperature, float humidity);
// How cold it feels: the index of the weather services of the U.S. and Canada (2001), with the wind 10 m above the ground. Its range is that of the U.S. one: up to 50 °F (10 °C), and
// from more than 3 mph (4.8 km/h) on. Canada says it only at 0 °C and below, and from 5 km/h on. That it ends at -60 °C and 200 km/h is this kit's
std::optional<float> wind_chill(float temperature, float wind);

} // namespace air

} // namespace arx
