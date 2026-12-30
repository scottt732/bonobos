#include "../series.hpp"
#include "../numbers.hpp"
#include "../units.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

namespace series {

Summary summary_of(const std::vector<float> &values)
{
    Summary all;
    for (const float value : values) {
        if (std::isfinite(value)) {
            all.low = all.count ? std::min(all.low, value) : value;
            all.high = all.count ? std::max(all.high, value) : value;
            all.last = value;
            all.count++;
        } else {
            all.holes++;
        }
        all.ends_in_a_hole = !std::isfinite(value);
    }
    return all;
}

Scale scale_of(const std::vector<float> &values, bool from_zero, int most)
{
    const Summary all = summary_of(values);
    double low = from_zero ? std::min(0.0f, all.low) : all.low, high = from_zero ? std::max(0.0f, all.high) : all.high;
    if (all.count == 0) {
        return {};
    }
    most = std::max(2, most);      // From below 0 to above it takes two
    if (low == high) {
        const double step = low == 0 ? 1 : std::pow(10, std::floor(std::log10(std::fabs(low)) + 1e-9));
        low -= from_zero ? 0 : step;
        high += step;
    }
    // The smallest step that is round and enough
    for (double power = std::pow(10, std::floor(std::log10((high - low) / most)) - 1);; power *= 10) {
        for (const int times : {1, 2, 5}) {
            const double step = times * power;
            const double first = std::floor(low / step + 1e-6) * step, last = std::ceil(high / step - 1e-6) * step;
            if (std::lround((last - first) / step) <= most) {
                return {static_cast<float>(first), static_cast<float>(last), static_cast<float>(step)};
            }
        }
    }
}

float share_of(float value, float low, float high)
{
    return high > low && std::isfinite(value) ? std::clamp((value - low) / (high - low), 0.0f, 1.0f) : 0;
}

int nearest(float share, int count)
{
    return count < 2 || !std::isfinite(share) ? 0 : std::clamp(to_whole(share * static_cast<float>(count - 1)), 0, count - 1);
}

Span span_of(const std::vector<float> &values, float least_step)
{
    const Summary all = summary_of(values);
    const double low = static_cast<double>(all.low), high = static_cast<double>(all.high);
    const double half = std::isfinite(least_step) && least_step > 0 && all.count ? units::meant(least_step) * LEAST_STEPS / 2 : 0;
    if (high - low >= 2 * half) {
        return {all.low, all.high};
    }
    const double middle = (low + high) / 2;
    return {static_cast<float>(middle - half), static_cast<float>(middle + half)};
}

std::vector<Piece> pieces_of(const std::vector<float> &values)
{
    std::vector<Piece> all;
    bool open = false;
    for (int i = 0; i < static_cast<int>(values.size()); i++) {
        const bool known = std::isfinite(values[static_cast<size_t>(i)]);
        if (known && !open) {
            all.push_back({i, i});
        } else if (known) {
            all.back().to = i;
        }
        open = known;
    }
    return all;
}

int newest(int count, int room, int each)
{
    return std::max(0, count - std::max(0, room) / std::max(1, each));
}

} // namespace series

} // namespace arx
