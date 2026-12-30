#include "../ranges.hpp"
#include "../series.hpp"
#include "../numbers.hpp"
#include "../units.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace arx {

namespace scales {

ValueScale fitted(ValueScale scale, float min, float max)
{
    const std::vector<ScalePoint> &points = scale.points;
    if (scale.kind == ScaleKind::Points) {
        bool fine = points.size() > 1 && points.front().at == 0 && points.back().at == 1;
        for (size_t i = 0; i < points.size(); i++) {
            fine = fine && std::isfinite(points[i].at) && std::isfinite(points[i].value) && (!i || (points[i].at > points[i - 1].at && points[i].value > points[i - 1].value));
        }
        if (fine) {
            scale.min = static_cast<float>(points.front().value), scale.max = static_cast<float>(points.back().value);
            return scale;
        }
    }
    scale.min = std::isfinite(min) ? min : 0, scale.max = std::isfinite(max) && max > scale.min ? max : scale.min;
    scale.points.clear();
    if (scale.kind == ScaleKind::Points || (scale.kind == ScaleKind::Log && !(scale.min > 0))) {
        scale.kind = ScaleKind::Even;
    }
    return scale;
}

static double share_in(const ValueScale &scale, double value)
{
    const double min = static_cast<double>(scale.min), max = static_cast<double>(scale.max);
    if (!(max > min) || std::isnan(value)) {
        return 0;
    }
    value = std::fmin(std::fmax(value, min), max);
    if (scale.kind == ScaleKind::Log) {
        return std::log(value / min) / std::log(max / min);
    }
    for (size_t i = 1; scale.kind == ScaleKind::Points && i < scale.points.size(); i++) {
        const double low = scale.points[i - 1].value, high = scale.points[i].value, from = scale.points[i - 1].at, to = scale.points[i].at;
        if (value <= high) {
            return from + (to - from) * (value - low) / (high - low);
        }
    }
    return (value - min) / (max - min);
}

static double value_in(const ValueScale &scale, double share)
{
    const double min = static_cast<double>(scale.min), max = static_cast<double>(scale.max);
    if (!(share > 0) || share >= 1) {
        return share >= 1 ? max : min;
    }
    if (scale.kind == ScaleKind::Log) {
        return min * std::pow(max / min, share);
    }
    for (size_t i = 1; scale.kind == ScaleKind::Points && i < scale.points.size(); i++) {
        const double low = scale.points[i - 1].value, high = scale.points[i].value, from = scale.points[i - 1].at, to = scale.points[i].at;
        if (share <= to) {
            return low + (high - low) * (share - from) / (to - from);
        }
    }
    return std::fma(max - min, share, min);     // In one, or it would go by the compiler whether it joins the two
}

float share_of(const ValueScale &scale, float value)
{
    return static_cast<float>(share_in(scale, static_cast<double>(value)));
}

float value_of(const ValueScale &scale, float share)
{
    return static_cast<float>(value_in(scale, static_cast<double>(share)));
}

float value_at(const ValueScale &scale, int steps, int at)
{
    const double value = value_in(scale, steps > 0 ? static_cast<double>(std::clamp(at, 0, steps)) / steps : 0);
    // Where it goes through 0 it is that, and not what is left over from adding
    return std::fabs(value) < (static_cast<double>(scale.max) - static_cast<double>(scale.min)) * 1e-9 ? 0 : static_cast<float>(value);
}

// A middle is one also where a float, or the seven digits that somebody wrote, are a little above it
static int nearest(int steps, double share)
{
    return std::isnan(share) ? 0 : static_cast<int>(std::ceil(std::fmin(std::fmax(share, 0), 1) * std::max(0, steps) - 0.5 - 1e-5));
}

int step_at(int steps, float share)
{
    return nearest(steps, static_cast<double>(share));
}

int at_of(const ValueScale &scale, int steps, float value)
{
    return nearest(steps, share_in(scale, static_cast<double>(value)));
}

int nudged(int steps, int at, int by)
{
    return static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(at) + by, 0, std::max(0, steps)));
}

} // namespace scales

std::string Says::operator()(float value) const
{
    if (by) {
        return by(value);
    }
    for (const Said &one : these) {
        if (std::fabs(one.value - value) <= 1e-4f * std::fmax(1.0f, std::fabs(value))) {
            return one.text;
        }
    }
    return {};
}

bool same_value(float a, float b)
{
    const double value = static_cast<double>(b);
    return std::fabs(static_cast<double>(a) - value) <= 1e-6 * std::fmax(1.0, std::fabs(value));
}

std::optional<std::string> Says::own(float value, const std::function<float(float)> &way) const
{
    if (!given()) {
        return {};
    }
    if (by) {
        return by(value);
    }
    for (const Said &one : these) {
        if (std::isfinite(one.value) && same_value(way ? way(one.value) : one.value, value)) {
            return one.text;
        }
    }
    return std::string();
}

Travel::Travel(float min, float max, float step, ValueScale scale, int steps, std::vector<Mark> marks)
    : _step(step > 0 && std::isfinite(step) ? step : 1), _each(units::meant(_step)), _steps(scale.kind == ScaleKind::Unsaid && steps <= 0 ? 0 : steps > 0 ? std::min(steps, scales::MOST_STEPS) : scales::STEPS), _scale(scales::fitted(std::move(scale), min, max))
{
    if (scaled() && _scale.kind == ScaleKind::Unsaid) {
        _scale.kind = ScaleKind::Even;              // A number of steps says that there is one
    }
    _low = units::meant(_scale.min);
    for (Mark &one : marks) {
        if (one.at && scaled()) {
            if (*one.at < 0 || *one.at > _steps) {
                continue;
            }
        } else if (one.value && std::isfinite(*one.value) && *one.value >= _scale.min && *one.value <= _scale.max) {
            one.at = scaled() ? std::optional<int>(at(*one.value)) : std::nullopt;
        } else {
            continue;
        }
        if (!scaled()) {
            one.value = fit(*one.value);
        } else if (*one.at == 0 || *one.at == _steps || !one.value || !std::isfinite(*one.value) || at(*one.value) != *one.at) {        // The ends are the ends, and the step goes before the value
            one.value = scales::value_at(_scale, _steps, *one.at);
        }
        _marks.push_back(std::move(one));
    }
    std::stable_sort(_marks.begin(), _marks.end(), [](const Mark &a, const Mark &b) { return *a.value < *b.value; });
    _marks.erase(std::unique(_marks.begin(), _marks.end(), [&](const Mark &a, const Mark &b) { return scaled() ? *a.at == *b.at : *a.value == *b.value; }), _marks.end());
}

int Travel::count() const
{
    return scaled() ? _steps : static_cast<int>(std::fmin((max() - min()) / _step, 1e9f));
}

double Travel::step_at(float value) const
{
    const double steps = (static_cast<double>(within(min(), value, max(), min())) - _low) / _each;
    return std::round(steps + 1e-5);        // From the middle up, also where a float is a little below it
}

float Travel::value_of(double steps) const
{
    // Counted from 0 where 0 is on a step. That is one multiplication, so 0 is 0. Otherwise the sum is made in one, too, or it would go by the compiler what comes of it
    const double below = _low / _each, whole = std::round(below);
    const double value = std::fabs(below - whole) < 1e-6 * std::fmax(1, std::fabs(below)) ? (whole + steps) * _each : std::fma(steps, _each, _low);
    return std::clamp(static_cast<float>(value), min(), max()) + 0.0f;      // Not -0
}

float Travel::value(int at) const
{
    if (at > 0 && at < _steps) {
        for (const Mark &one : _marks) {
            if (one.at == at) {
                return *one.value;
            }
        }
    }
    return scales::value_at(_scale, _steps, at);
}

float Travel::fit(float value) const
{
    return scaled() ? this->value(at(value)) : value_of(step_at(value));
}

float Travel::taken(float value, float otherwise) const
{
    return !std::isfinite(value) ? otherwise : scaled() ? within(min(), value, max(), min()) : fit(value);
}

float Travel::exact(float value) const
{
    if (!scaled()) {
        return _step;
    }
    const int here = at(value), next = here < _steps ? here + 1 : here - 1;
    const double apart = std::fabs(static_cast<double>(this->value(next)) - static_cast<double>(this->value(here)));
    static constexpr float EXACT[] = {1, 0.1f, 0.01f, 0.001f, 0.0001f, 0.00001f, 0.000001f};
    int digits = 0;
    while (digits < 6 && static_cast<double>(EXACT[digits]) > apart * (1 + 1e-6)) {
        digits++;
    }
    // Without zeros at its end
    const float rounded = units::rounded(value, EXACT[digits]);
    while (digits > 0 && std::fabs(rounded - units::rounded(rounded, EXACT[digits - 1])) < EXACT[digits] / 2) {
        digits--;
    }
    return EXACT[digits];
}

float Travel::under(float share) const
{
    // On the way itself, where the steps lie evenly
    return scaled() ? value(scales::step_at(_steps, share)) : fit(min() + (max() - min()) * std::clamp(share, 0.0f, 1.0f));
}

float Travel::moved(float from, int by) const
{
    if (scaled()) {
        return value(scales::nudged(_steps, at(from), by));
    }
    // From between two steps, where an app or a spring may have put it, the first one goes to the nearest on that side
    const float near = fit(from);
    const bool there = by && std::isfinite(from) && std::fabs(near - from) > _step * 1e-3f && (by > 0) == (near > from);
    return value_of(std::fmin(std::fmax(step_at(from) + by - (there ? (by > 0 ? 1 : -1) : 0), -1), 1e15));
}

const Mark *Travel::mark_at(float value) const
{
    for (const Mark &one : _marks) {
        if (scaled() ? *one.at == at(value) : std::fabs(*one.value - value) <= _step * 1e-3f) {
            return &one;
        }
    }
    return nullptr;
}

float Travel::turned(float from, int steps, int each, int &leaving) const
{
    const int by = steps < 0 ? -1 : 1;
    for (int64_t left = std::llabs(static_cast<long long>(steps)); left > 0; left--) {
        if (leaving == by) {
            leaving = 0;                            // The one more that it takes
            continue;
        }
        leaving = 0;
        float to = moved(from, by * std::max(1, each));
        for (const Mark &one : _marks) {
            if (&one != mark_at(from) && (by > 0 ? *one.value > from && *one.value <= to : *one.value < from && *one.value >= to)) {
                to = *one.value;
                leaving = by;
            }
        }
        if (to == from) {
            break;                                  // Its end
        }
        from = to;
    }
    return from;
}

Lit lit(const Travel &way, float share, FillFrom fill, std::optional<float> from)
{
    if (fill == FillFrom::None) {
        return {};
    }
    const float begins = from && std::isfinite(*from) ? way.place(*from) : fill == FillFrom::Zero && way.min() < 0 && way.max() > 0 ? way.place(0) : 0;
    return {std::min(share, begins), std::max(share, begins)};
}

int Pickup::way(const Travel &way, std::optional<float> value, TakesHold how) const
{
    return !_at || _has || !value || how != TakesHold::Pickup ? 0 : way.fit(*_at) < way.fit(*value) ? 1 : -1;
}

float Pickup::target(const Travel &way) const
{
    if (!_bend) {
        return way.fit(at());
    }
    const float share = way.share(at()), from = _bend->at, value = _bend->value;
    return way.under(share > from ? value + (1 - value) * (share - from) / (1 - from) : share < from ? value * share / from : value);
}

bool Pickup::moved(const Travel &way, float to, std::optional<float> value, TakesHold how)
{
    if (!std::isfinite(to)) {
        return false;
    }
    how = value ? how : TakesHold::Jump;                        // There is nothing to reach
    const std::optional<float> before = std::exchange(_at, to);
    const float share = way.share(to);
    if (!_has) {
        const float there = value ? way.share(*value) : 0;
        const bool passed = value && before && (way.share(*before) - there) * (share - there) <= 0;
        if (!passed && !(value && way.fit(to) == way.fit(*value))) {
            // It may be what the hardware says by itself, or a hand that moved it while it had to reach the value
            if (!_rest || how == TakesHold::Pickup) {
                _rest = to;
            }
            const float rest = way.share(*_rest);
            if (std::fabs(share - rest) < TOUCH - 1e-5f) {      // A float of 0.52 less one of 0.5 isn't quite 0.02
                return false;
            }
            if (how == TakesHold::Scaled) {
                _bend = {rest, there};
            }
        }
        _has = true;
        _goal = value ? way.fit(*value) : NAN;                  // It is there already. What nobody knows isn't anywhere
    }
    if (_bend && (share <= 0 || share >= 1) && share != _bend->at) {
        _bend.reset();                                          // Both are at an end, and go together from there
    }
    const float goal = target(way);
    return !(std::exchange(_goal, goal) == goal);               // It trembles, and steps are all that counts
}

void Pickup::value_is(const Travel &way, std::optional<float> value)
{
    if (!value || (_has && way.fit(*value) == _goal)) {
        return;
    }
    if (_has) {
        let_go();
    }
    if (_at && way.fit(*_at) == way.fit(*value)) {
        _has = true, _goal = way.fit(*value);
    }
}

void Pickup::lies(const Travel &way, float at, std::optional<float> value)
{
    if (std::isfinite(at)) {
        _at = at;
        let_go();
        value_is(way, value);
    }
}

void Pickup::let_go()
{
    _has = false;
    _rest = _at;
    _bend.reset();
}

std::vector<float> ruled(const Travel &way, int most)
{
    std::vector<float> all;
    most = std::max(2, most);
    if (way.scale().kind == ScaleKind::Points) {
        const std::vector<ScalePoint> &points = way.scale().points;
        const int count = static_cast<int>(points.size()), every = (count + most - 1) / most;
        for (int i = 0; i < count; i += every) {
            all.push_back(static_cast<float>(points[static_cast<size_t>(i)].value));
        }
        return all;
    }
    if (way.scale().kind == ScaleKind::Log) {
        for (const std::vector<int> &times : {std::vector<int>{1, 2, 5}, std::vector<int>{1, 3}, std::vector<int>{1}}) {
            all.clear();
            for (double power = std::pow(10, std::floor(std::log10(static_cast<double>(way.min())))); power <= static_cast<double>(way.max()); power *= 10) {
                for (const int time : times) {
                    const double value = time * power;
                    if (value >= static_cast<double>(way.min()) * (1 - 1e-6) && value <= static_cast<double>(way.max()) * (1 + 1e-6)) {
                        all.push_back(static_cast<float>(value));
                    }
                }
            }
            if (static_cast<int>(all.size()) <= most) {
                break;
            }
        }
        return all;
    }
    const series::Scale scale = series::scale_of({way.min(), way.max()}, false, most);
    for (int i = 0; i <= to_whole((scale.high - scale.low) / scale.step); i++) {
        const float value = units::rounded(scale.low + static_cast<float>(i) * scale.step, scale.step);
        if (value >= way.min() - scale.step * 1e-3f && value <= way.max() + scale.step * 1e-3f) {
            all.push_back(value);
        }
    }
    return all;
}

} // namespace arx
