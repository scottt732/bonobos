#include "../motion.hpp"

#include <cmath>

namespace arx {

namespace motion {

static constexpr double DEGREES = 180 / 3.14159265358979323846;

static bool is_one(const Three &of)
{
    return std::isfinite(of.x) && std::isfinite(of.y) && std::isfinite(of.z);
}

// Roll and pitch, in radians
static bool angles(const Three &gravity, double &roll, double &pitch)
{
    if (!is_one(gravity) || magnitude(gravity) < 1e-6f) {
        return false;
    }
    const double x = static_cast<double>(gravity.x), y = static_cast<double>(gravity.y), z = static_cast<double>(gravity.z);
    roll = std::hypot(y, z) < 1e-6 * std::hypot(x, y, z) ? 0 : std::atan2(y, z);        // Straight up or down there is no left and right
    pitch = std::atan2(-x, y * std::sin(roll) + z * std::cos(roll));
    return true;
}

std::optional<Tilt> tilt_of(const Three &gravity)
{
    double roll = 0, pitch = 0;
    if (!angles(gravity, roll, pitch)) {
        return {};
    }
    return Tilt{static_cast<float>(pitch * DEGREES), static_cast<float>(roll * DEGREES)};
}

float off_level(const Tilt &tilt)
{
    const double flat = std::cos(static_cast<double>(tilt.pitch) / DEGREES) * std::cos(static_cast<double>(tilt.roll) / DEGREES);
    return static_cast<float>(std::acos(std::fmax(-1, std::fmin(1, flat))) * DEGREES);
}

std::optional<float> heading(const Three &gravity, const Three &field)
{
    double roll = 0, pitch = 0;
    if (!angles(gravity, roll, pitch) || !is_one(field)) {
        return {};
    }
    const double x = static_cast<double>(field.x), y = static_cast<double>(field.y), z = static_cast<double>(field.z);
    const double right = z * std::sin(roll) - y * std::cos(roll), front = x * std::cos(pitch) + (y * std::sin(roll) + z * std::cos(roll)) * std::sin(pitch);
    if (std::hypot(right, front) <= 1e-3 * std::hypot(x, y, z)) {
        return {};
    }
    return around(static_cast<float>(std::atan2(right, front) * DEGREES));
}

float around(float degrees)
{
    if (!std::isfinite(degrees)) {
        return 0;
    }
    float all = std::fmod(degrees, 360.0f);
    all += all < 0 ? 360.0f : 0.0f;
    return all >= 360 || all == 0 ? 0 : all;        // Neither 360 nor -0
}

float turn(float from, float to)
{
    const float all = around(to - from);
    return all > 180 ? all - 360 : all;
}

int point_of(float degrees, int points)
{
    points = points == 4 || points == 16 ? points : 8;
    const double each = 360.0 / points;
    return static_cast<int>(std::floor(static_cast<double>(around(degrees)) / each + 0.5)) % points * (16 / points);
}

float magnitude(const Three &of)
{
    return static_cast<float>(std::hypot(static_cast<double>(of.x), static_cast<double>(of.y), static_cast<double>(of.z)));
}

Horizon::Horizon(float pitch, float roll) : _pitch(std::fmin(90.0, std::fmax(-90.0, static_cast<double>(pitch))) / static_cast<double>(TO_THE_EDGE))
{
    const double turned = static_cast<double>(turn(0, roll)) / 57.29577951308232;
    _across = std::cos(turned), _down = std::sin(turned);
    _across = std::fabs(_across) < 1e-6 ? 0 : _across;          // At 90 and 180 degrees it is upright, or flat, and not almost
    _down = std::fabs(_down) < 1e-6 ? 0 : _down;
}

float Horizon::below(float x, float y) const
{
    return static_cast<float>(static_cast<double>(x) * _down + static_cast<double>(y) * _across - _pitch);
}

Horizon::Place Horizon::on_line(float degrees, float along) const
{
    const double under = _pitch - static_cast<double>(degrees) / static_cast<double>(TO_THE_EDGE), right = static_cast<double>(along);
    return {static_cast<float>(right * _across + under * _down), static_cast<float>(-right * _down + under * _across)};
}

int Horizon::higher_end() const
{
    const double slope = _across * _down;
    return slope > 0 ? 1 : slope < 0 ? -1 : 0;
}

std::optional<float> Horizon::crosses() const
{
    return _across == 0 ? std::nullopt : std::optional<float>(static_cast<float>(_pitch / _across));
}

int gone_by(int64_t after, int words, int gap, int each)
{
    const int64_t way = static_cast<int64_t>(words) + gap;
    if (after <= 0 || way <= 0 || each <= 0) {
        return 0;
    }
    const int64_t lasts = (way * 1000 + each - 1) / each, now = after % (MARQUEE_REST + lasts) - MARQUEE_REST;
    return now <= 0 ? 0 : static_cast<int>(now * each / 1000);
}

} // namespace motion

} // namespace arx
