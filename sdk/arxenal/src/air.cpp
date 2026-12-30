#include "../air.hpp"

#include <cmath>

namespace arx {

namespace air {

// Sea level of the standard atmosphere: 288.15 K, 0.0065 K less for each metre, and the exponent g M / (R L) with g 9.80665 m/s², M 0.0289644 kg/mol and R 8.31432 J/(mol K), both as
// the U.S. Standard Atmosphere of 1976 has them. ISO 2533 has 28.964420 kg/kmol for M, which makes no difference in the digits here. The lowest height is this kit's
static constexpr double KELVIN = 288.15, LAPSE = 0.0065, POWER = 9.80665 * 0.0289644 / (8.31432 * LAPSE), LOWEST = -610, HIGHEST = 11000;

std::optional<float> altitude(float pressure, float reference)
{
    if (!(pressure > 0) || !(reference > 0) || !std::isfinite(pressure) || !std::isfinite(reference)) {
        return {};
    }
    const double high = KELVIN / LAPSE * (1 - std::pow(static_cast<double>(pressure) / static_cast<double>(reference), 1 / POWER));
    return high >= LOWEST - 0.5 && high <= HIGHEST + 0.5 ? std::optional<float>(static_cast<float>(high)) : std::nullopt;
}

static double share_at(double altitude)
{
    return std::pow(1 - LAPSE * altitude / KELVIN, POWER);
}

std::optional<float> pressure_at(float altitude, float reference)
{
    const double high = static_cast<double>(altitude);
    if (!(high >= LOWEST && high <= HIGHEST) || !(reference > 0) || !std::isfinite(reference)) {
        return {};
    }
    return static_cast<float>(static_cast<double>(reference) * share_at(high));
}

std::optional<float> at_sea_level(float pressure, float altitude)
{
    const double high = static_cast<double>(altitude);
    if (!(high >= LOWEST && high <= HIGHEST) || !(pressure > 0) || !std::isfinite(pressure)) {
        return {};
    }
    return static_cast<float>(static_cast<double>(pressure) / share_at(high));
}

std::optional<float> dew_point(float temperature, float humidity)
{
    if (!(temperature >= -40 && temperature <= 50) || !(humidity > 0 && humidity <= 100)) {
        return {};
    }
    constexpr double A = 17.625, B = 243.04;
    const double t = static_cast<double>(temperature), part = std::log(static_cast<double>(humidity) / 100) + A * t / (B + t);
    return static_cast<float>(B * part / (A - part));
}

std::optional<float> heat_index(float temperature, float humidity)
{
    const double t = static_cast<double>(temperature) * 9 / 5 + 32, r = static_cast<double>(humidity);
    if (!(t >= 49.99 && t <= 120.01) || !(r >= 0 && r <= 100)) {
        return {};
    }
    const double simple = (0.5 * (t + 61 + (t - 68) * 1.2 + r * 0.094) + t) / 2;
    if (simple < 80) {
        return static_cast<float>((simple - 32) * 5 / 9);
    }
    double hot = -42.379 + 2.04901523 * t + 10.14333127 * r - 0.22475541 * t * r - 0.00683783 * t * t - 0.05481717 * r * r + 0.00122874 * t * t * r + 0.00085282 * t * r * r - 0.00000199 * t * t * r * r;
    constexpr double UNSURE = 0.01;                 // 80 °F as °C isn't quite 80 °F any more
    if (r < 13 && t >= 80 - UNSURE && t <= 112 + UNSURE) {      // What the service takes off in dry air, and adds in humid air that isn't very hot
        hot -= (13 - r) / 4 * std::sqrt(std::fmax(0, 17 - std::fabs(t - 95)) / 17);
    } else if (r > 85 && t >= 80 - UNSURE && t <= 87) {
        hot += (r - 85) / 10 * ((87 - t) / 5);
    }
    return static_cast<float>((hot - 32) * 5 / 9);
}

std::optional<float> wind_chill(float temperature, float wind)
{
    const double t = static_cast<double>(temperature), v = static_cast<double>(wind) * 3.6;
    if (!(t <= 10 && t >= -60) || !(v > 4.8 && v < 200)) {
        return {};
    }
    const double power = std::pow(v, 0.16);
    return static_cast<float>(13.12 + 0.6215 * t - 11.37 * power + 0.3965 * t * power);
}

} // namespace air

} // namespace arx
