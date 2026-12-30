#include "../units.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace arx {

namespace units {

double meant(float number)
{
    if (!std::isfinite(number)) {
        return 0;
    }
    if (number == std::round(number) && std::fabs(number) < 1e7f) {
        return static_cast<double>(number);
    }
    // The steps that numbers are rounded to. A chip without doubles takes long to write one and to read it again
    static constexpr double PARTS[] = {0.1, 0.01, 0.001, 0.0001, 0.00001, 0.000001};
    for (const double part : PARTS) {
        if (number == static_cast<float>(part)) {
            return part;
        }
    }
    char text[32];
    snprintf(text, sizeof(text), "%.7g", static_cast<double>(number));
    return strtod(text, nullptr);
}

float to_base(float value, const Unit &unit)
{
    return static_cast<float>(static_cast<double>(value) * static_cast<double>(unit.factor) + static_cast<double>(unit.offset));
}

float from_base(float value, const Unit &unit)
{
    return static_cast<float>((static_cast<double>(value) - static_cast<double>(unit.offset)) / static_cast<double>(unit.factor != 0 ? unit.factor : 1));
}

float stepped(float value, float step, int steps)
{
    const double each = step > 0 && std::isfinite(step) ? meant(step) : 1, at = static_cast<double>(value) / each, near = std::round(at);
    // Converted numbers are a little beside the step that they stand for
    const double from = std::fabs(at - near) < 1e-3 ? near : steps > 0 ? std::floor(at) : steps < 0 ? std::ceil(at) : at;
    return static_cast<float>((from + steps) * each);
}

float rounded(float value, float step)
{
    if (!(step > 0) || !std::isfinite(value) || !std::isfinite(step)) {
        return value;
    }
    const double each = meant(step), steps = static_cast<double>(value) / each;
    // As far as a few floats are from each other there, and never so far that somebody could mean something else
    const double unsure = std::fmin(1e-4 + std::fabs(steps) * 4e-7, 0.01);
    return static_cast<float>(std::round(steps + (steps < 0 ? -unsure : unsure)) * each);
}

int digits_of(float step)
{
    if (!std::isfinite(step)) {
        return 0;
    }
    double rest = std::fabs(static_cast<double>(step));
    for (int digits = 0; digits <= 6; digits++, rest *= 10) {
        const double whole = std::round(rest);
        if (rest == 0 || (whole > 0 && std::fabs(rest - whole) <= rest * 1e-6)) {
            return digits;
        }
    }
    return 3;
}

} // namespace units

} // namespace arx
