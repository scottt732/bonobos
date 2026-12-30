#include "../measures.hpp"

#include <cmath>
#include <limits>

namespace arx {

namespace measures {

static constexpr const char *NAMES[COUNT] = {"temperature", "pressure", "length", "speed", "acceleration", "rotation", "magnetism", "mass", "volume", "energy"};

const char *name_of(Quantity quantity)
{
    return NAMES[static_cast<size_t>(quantity)];
}

// The factors are those of NIST Special Publication 811 (2008), appendix B.8, or follow from the exact ones there: a foot is 0.3048 m, an inch 0.0254 m, a
// pound 453.59237 g, a nautical mile 1852 m, a mile 1609.344 m, a US gallon 231 cubic inches, an imperial one 4.54609 l, standard gravity 9.80665 m/s²,
// a millimetre of mercury 133.3224 Pa and an inch of it 3386.389 Pa
const std::vector<Unit> &units_of(Quantity quantity)
{
    // Each is put together when it is first asked for, one after the other, so that never more than one is on the stack
    static constexpr struct {
        const char *label, *id;
        float factor, offset, step;
    } known[COUNT][4] = {
        {{"\xC2\xB0" "C", "c", 1, 0, 0.1f}, {"\xC2\xB0" "F", "f", 0.5555555556f, -17.7777777778f, 0.1f}, {"K", "k", 1, -273.15f, 0.1f}},
        {{"hPa", "hpa", 1, 0, 1}, {"kPa", "kpa", 10, 0, 0.1f}, {"inHg", "inhg", 33.86389f, 0, 0.01f}, {"mmHg", "mmhg", 1.333224f, 0, 1}},
        {{"m", "m", 1, 0, 0.01f}, {"cm", "cm", 0.01f, 0, 1}, {"ft", "ft", 0.3048f, 0, 0.1f}, {"in", "in", 0.0254f, 0, 0.1f}},
        {{"m/s", "ms", 1, 0, 0.1f}, {"km/h", "kmh", 0.2777777778f, 0, 1}, {"mph", "mph", 0.44704f, 0, 1}, {"kn", "kn", 0.5144444444f, 0, 1}},
        {{"m/s\xC2\xB2", "ms2", 1, 0, 0.1f}, {"g", "g", 9.80665f, 0, 0.01f}},
        {{"\xC2\xB0/s", "dps", 1, 0, 1}, {"rad/s", "rads", 57.2957795f, 0, 0.01f}},
        {{"\xC2\xB5" "T", "ut", 1, 0, 1}, {"G", "gauss", 100, 0, 0.01f}},
        {{"g", "g", 1, 0, 1}, {"kg", "kg", 1000, 0, 0.01f}, {"oz", "oz", 28.349523125f, 0, 0.1f}, {"lb", "lb", 453.59237f, 0, 0.01f}},
        {{"l", "l", 1, 0, 1}, {"m\xC2\xB3", "m3", 1000, 0, 0.01f}, {"gal", "gal", 3.785411784f, 0, 0.1f}, {"imp gal", "impgal", 4.54609f, 0, 0.1f}},
        {{"Wh", "wh", 1, 0, 1}, {"kWh", "kwh", 1000, 0, 0.01f}, {"kJ", "kj", 0.2777777778f, 0, 1}},
    };
    static std::vector<Unit> all[COUNT];
    std::vector<Unit> &units = all[static_cast<size_t>(quantity)];
    for (size_t i = 0; units.empty() || (i < 4 && i == units.size()); i++) {
        const auto &one = known[static_cast<size_t>(quantity)][i];
        if (!one.label) {
            break;
        }
        units.push_back({one.label, one.id, one.factor, one.offset, one.step});
    }
    return units;
}

const Unit &unit_at(Quantity quantity, int unit)
{
    const std::vector<Unit> &all = units_of(quantity);
    return all[unit >= 0 && unit < static_cast<int>(all.size()) ? static_cast<size_t>(unit) : 0];
}

const Unit &unit_named(Quantity quantity, const std::string &id)
{
    for (const Unit &one : units_of(quantity)) {
        if (one.id == id) {
            return one;
        }
    }
    return units_of(quantity)[0];
}

float shown(float value, const Unit &unit)
{
    return units::from_base(value, unit);
}

float rounded(float value, float step)
{
    return units::rounded(value, step);
}

int among(const std::vector<Span> &spans, float value)
{
    if (!std::isfinite(value)) {
        return -1;
    }
    int lowest = -1, highest = -1;
    for (int i = 0; i < static_cast<int>(spans.size()); i++) {
        const Span &one = spans[static_cast<size_t>(i)];
        if (value >= one.from && value < one.to) {
            return i;
        }
        lowest = lowest < 0 || one.from < spans[static_cast<size_t>(lowest)].from ? i : lowest;
        highest = highest < 0 || one.to > spans[static_cast<size_t>(highest)].to ? i : highest;
    }
    if (lowest < 0) {
        return -1;
    }
    return value < spans[static_cast<size_t>(lowest)].from ? lowest : value >= spans[static_cast<size_t>(highest)].to ? highest : -1;
}

std::optional<float> change(const std::vector<Sample> &samples, int64_t seconds)
{
    if (samples.size() < 2 || seconds <= 0) {
        return {};
    }
    for (size_t i = 0; i < samples.size(); i++) {
        if (!std::isfinite(samples[i].value) || (i && samples[i].at <= samples[i - 1].at)) {
            return {};
        }
    }
    const Sample &last = samples.back();
    const int64_t then = last.at - seconds;
    for (size_t i = samples.size() - 1; i-- > 0;) {
        const Sample &before = samples[i], &after = samples[i + 1];
        if (before.at <= then) {
            const double share = static_cast<double>(then - before.at) / static_cast<double>(after.at - before.at);
            return static_cast<float>(static_cast<double>(last.value) - (static_cast<double>(before.value) + (static_cast<double>(after.value) - static_cast<double>(before.value)) * share));
        }
    }
    return {};
}

} // namespace measures

} // namespace arx
