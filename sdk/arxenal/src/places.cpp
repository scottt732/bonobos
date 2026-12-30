#include "../places.hpp"
#include "../numbers.hpp"

#include <cmath>
#include <cstdint>

namespace arx {

namespace places {

static std::string with_digits(int64_t units, int64_t each, int after, int before)
{
    return digits(units / each, before) + "." + digits(units % each, after);
}

Parts parts_of(double degrees, PlaceForm form)
{
    Parts all;
    if (!std::isfinite(degrees) || std::fabs(degrees) > 360) {
        return all;
    }
    const double size = std::fabs(degrees);
    if (form == PlaceForm::Decimal) {
        const int64_t units = std::llround(size * 100000);
        all.degrees = static_cast<int>(units / 100000), all.rest = with_digits(units, 100000, 5, 1);
        all.negative = degrees < 0 && units;
    } else if (form == PlaceForm::Minutes) {
        const int64_t units = std::llround(size * 60000);
        all.degrees = static_cast<int>(units / 60000), all.minutes = static_cast<int>(units % 60000 / 1000), all.rest = with_digits(units % 60000, 1000, 3, 2);
        all.negative = degrees < 0 && units;
    } else {
        const int64_t units = std::llround(size * 36000);
        all.degrees = static_cast<int>(units / 36000), all.minutes = static_cast<int>(units % 36000 / 600), all.rest = with_digits(units % 600, 10, 1, 2);
        all.negative = degrees < 0 && units;
    }
    return all;
}

std::string text_of(double degrees, PlaceForm form)
{
    const Parts all = parts_of(degrees, form);
    if (all.rest.empty()) {
        return {};
    }
    const std::string whole = std::to_string(all.degrees) + "\xC2\xB0 ";
    if (form == PlaceForm::Decimal) {
        return all.rest + "\xC2\xB0";
    }
    if (form == PlaceForm::Minutes) {
        return whole + all.rest + "'";
    }
    return whole + (all.minutes < 10 ? "0" : "") + std::to_string(all.minutes) + "' " + all.rest + "\"";
}

bool is_place(double latitude, double longitude)
{
    return std::fabs(latitude) <= 90 && std::fabs(longitude) <= 180;       // False for what isn't a number
}

} // namespace places

} // namespace arx
