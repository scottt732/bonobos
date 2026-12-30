#pragma once

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "units.hpp"

// What sensors measure: the units it is written in, where a value lies, and how it changes
namespace arx {

// What an app hands in is always in the first unit of these
enum class Quantity : uint8_t {
    Temperature,        // °C, °F, K
    Pressure,           // hPa, kPa, inHg, mmHg
    Length,             // m, cm, ft, in
    Speed,              // m/s, km/h, mph, kn
    Acceleration,       // m/s², g
    Rotation,           // °/s, rad/s
    Magnetism,          // µT, G
    Mass,               // g, kg, oz, lb
    Volume,             // l, m³, US gallons, imperial gallons
    Energy,             // Wh, kWh, kJ
};
// The same units by name, in their order
enum class TemperatureUnit : uint8_t { C, F, K };
enum class PressureUnit : uint8_t { Hpa, Kpa, Inhg, Mmhg };
enum class LengthUnit : uint8_t { M, Cm, Ft, In };
enum class SpeedUnit : uint8_t { Ms, Kmh, Mph, Kn };
enum class MassUnit : uint8_t { G, Kg, Oz, Lb };
enum class VolumeUnit : uint8_t { L, M3, Gal, Impgal };
enum class EnergyUnit : uint8_t { Wh, Kwh, Kj };

// A number that may not be known. What isn't a number, as some sensors say while they have nothing to say, isn't known either
struct Maybe : std::optional<float> {
    Maybe() = default;
    Maybe(std::nullopt_t) {}
    Maybe(float value) : std::optional<float>(std::isfinite(value) ? std::optional<float>(value) : std::nullopt) {}
    Maybe(const std::optional<float> &other) : std::optional<float>(other && std::isfinite(*other) ? other : std::nullopt) {}
};

// This needs only the standard library, not LVGL or the rest of the kit
namespace measures {

constexpr int COUNT = 10;
const char *name_of(Quantity quantity);
// Those that a stepper takes, too. The first has factor 1. `step` is how exact it is written if nobody says it. Their labels are never translated
const std::vector<Unit> &units_of(Quantity quantity);
const Unit &unit_at(Quantity quantity, int unit);       // The first, if there is none with that number
const Unit &unit_named(Quantity quantity, const std::string &id);      // Or with that id
float shown(float value, const Unit &unit);             // units::from_base

// units::rounded(). What is written and what a value counts as both go by this, so that they can't say different things
float rounded(float value, float step);

// A part of a scale, with `from` in it and `to` not
struct Span {
    float from = 0, to = 0;
};
// Which one the value is in, or -1 between two of them. What is below all of them belongs to the lowest, and what is above all to the highest
int among(const std::vector<Span> &spans, float value);

struct Sample {
    int64_t at = 0;             // Seconds since anything, the same for all
    float value = 0;
};
// How much it changed in the last so many seconds, up to the last of the samples. They come in order, and the value back then is taken from the two
// around that time. Nothing if they don't go back that far, or aren't in order
std::optional<float> change(const std::vector<Sample> &samples, int64_t seconds);

} // namespace measures

} // namespace arx
