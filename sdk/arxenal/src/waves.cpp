#include "../waves.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static constexpr double E = 2.718281828459045235;       // pow() is called anyway, and exp() nowhere else

namespace envelopes {

static EnvelopeStage stage(const char *id, std::optional<float> time, std::optional<float> level, bool fixed)
{
    EnvelopeStage one;
    one.id = id;
    one.time = time;
    one.level = level;
    one.fixed = fixed;
    return one;
}

std::vector<EnvelopeStage> adsr(float attack, float decay, float sustain, float release)
{
    return {stage("attack", attack, 1, true), stage("decay", decay, {}, false), stage("sustain", {}, sustain, false), stage("release", release, 0, true)};
}

std::vector<EnvelopeStage> ahdsr(float attack, float hold, float decay, float sustain, float release)
{
    std::vector<EnvelopeStage> all = adsr(attack, decay, sustain, release);
    all.insert(all.begin() + 1, stage("hold", hold, 1, true));
    return all;
}

std::vector<EnvelopeStage> ad(float attack, float decay)
{
    return {stage("attack", attack, 1, true), stage("decay", decay, 0, true)};
}

float level_of(const std::vector<EnvelopeStage> &stages, size_t index)
{
    for (size_t i = index; i < stages.size(); i++) {
        if (stages[i].level && std::isfinite(*stages[i].level)) {
            return std::clamp(*stages[i].level, 0.0f, 1.0f);
        }
    }
    return 0;
}

// (1 - e^(-kt)) / (1 - e^(-k)), as a capacitor is charged, with k up to 6. The bend is the kit's own: synthesizers differ
float bend(float share, float curve)
{
    share = std::clamp(share, 0.0f, 1.0f);
    const double k = 6 * static_cast<double>(std::clamp(curve, -1.0f, 1.0f));
    return std::fabs(k) < 1e-3 ? share : static_cast<float>((1 - std::pow(E, -k * static_cast<double>(share))) / (1 - std::pow(E, -k)));
}

static float room_of(size_t timed, size_t held)
{
    return 1 / std::max(1e-6f, static_cast<float>(timed) + HELD * static_cast<float>(held));
}

Travel way_of(const EnvelopeStage &stage, const Travel &times)
{
    return stage.place ? Travel(0, 1, 0.001f, ScaleKind::Even, stage.steps) : times;
}

Travel level_way(const EnvelopeStage &stage)
{
    return stage.level_steps > 0 ? Travel(0, 1, 0.001f, ScaleKind::Even, stage.level_steps) : Travel(0, 1, 0.01f);
}

std::vector<Span> picture_of(const std::vector<EnvelopeStage> &stages, const Travel &times)
{
    const size_t timed = static_cast<size_t>(std::count_if(stages.begin(), stages.end(), [](const EnvelopeStage &one) { return !one.lasts(); }));
    const float room = room_of(timed, stages.size() - timed);
    std::vector<Span> all;
    float x = 0, y = 0;
    for (size_t i = 0; i < stages.size(); i++) {
        const float wide = room * (stages[i].place ? LEAST + (1 - LEAST) * std::clamp(std::isfinite(*stages[i].place) ? *stages[i].place : 0.0f, 0.0f, 1.0f) : stages[i].time ? LEAST + (1 - LEAST) * times.share(*stages[i].time) : HELD), to = level_of(stages, i);
        all.push_back({x, stages[i].lasts() ? to : y, x + wide, to});      // What lasts is on its level all the time
        x += wide, y = to;
    }
    return all;
}

float time_share(float width, size_t timed, size_t held)
{
    return std::clamp((width / room_of(timed, held) - LEAST) / (1 - LEAST), 0.0f, 1.0f);
}

} // namespace envelopes

namespace waves {

float at(WaveShape shape, float phase)
{
    const float t = phase - std::floor(phase);
    switch (shape) {
    case WaveShape::Sine: return std::sin(t * 6.2831853f);
    case WaveShape::Triangle: return t < 0.25f ? 4 * t : t < 0.75f ? 2 - 4 * t : 4 * t - 4;
    case WaveShape::Saw: return 2 * t - 1;
    case WaveShape::SawDown: return 1 - 2 * t;
    case WaveShape::Square: return t < 0.5f ? 1 : -1;
    default: return 0;
    }
}

std::vector<float> samples_of(WaveShape shape, int count, float turns)
{
    std::vector<float> all;
    for (int i = 0; i < count; i++) {
        all.push_back(at(shape, turns * static_cast<float>(i) / static_cast<float>(count)));
    }
    return all;
}

Column column_of(const std::vector<float> &samples, double from, double to)
{
    if (samples.empty()) {
        return {};
    }
    const auto sample = [&](size_t i) { return std::isfinite(samples[i]) ? samples[i] : 0.0f; };
    const double last = static_cast<double>(samples.size() - 1);
    from = std::clamp(from, 0.0, last), to = std::clamp(to, from, last);
    const auto between = [&](double place) {
        const auto before = static_cast<size_t>(std::floor(place)), after = std::min(samples.size() - 1, before + 1);
        return sample(before) + (sample(after) - sample(before)) * static_cast<float>(place - std::floor(place));
    };
    Column one = {std::min(between(from), between(to)), std::max(between(from), between(to))};
    for (auto k = static_cast<size_t>(std::ceil(from)); static_cast<double>(k) <= to && k < samples.size(); k++) {
        one.low = std::min(one.low, sample(k)), one.high = std::max(one.high, sample(k));
    }
    return one;
}

std::vector<Column> columns_of(const std::vector<float> &samples, float from, float to, int count)
{
    std::vector<Column> all;
    if (samples.empty() || count < 1) {
        return all;
    }
    const double last = static_cast<double>(samples.size() - 1), begin = std::clamp(static_cast<double>(from), 0.0, 1.0) * last, end = std::clamp(static_cast<double>(to), 0.0, 1.0) * last;
    for (int i = 0; i < count; i++) {
        all.push_back(column_of(samples, begin + (end - begin) * i / count, begin + (end - begin) * (i + 1) / count));
    }
    return all;
}

float hz_of(size_t level, size_t count, bool even, float low_hz, float high_hz)
{
    const float share = count > 1 ? static_cast<float>(level) / static_cast<float>(count - 1) : 0;
    return even || low_hz <= 0 ? low_hz + (high_hz - low_hz) * share : static_cast<float>(static_cast<double>(low_hz) * std::pow(static_cast<double>(high_hz) / static_cast<double>(low_hz), static_cast<double>(share)));
}

std::vector<Column> spectrum_of(const std::vector<float> &levels, bool even, float low_hz, float high_hz, int count)
{
    if (!even || low_hz <= 0 || high_hz <= low_hz) {
        return columns_of(levels, 0, 1, count);
    }
    std::vector<Column> all;
    const double last = static_cast<double>(levels.size()) - 1, times = static_cast<double>(high_hz) / static_cast<double>(low_hz);
    const auto place = [&](double share) { return (std::pow(times, share) - 1) / (times - 1) * last; };
    for (int i = 0; i < count && !levels.empty(); i++) {
        all.push_back(column_of(levels, place(static_cast<double>(i) / count), place(static_cast<double>(i + 1) / count)));
    }
    return all;
}

size_t first_rise(const std::vector<float> &samples, float through)
{
    for (size_t i = 1; i < samples.size(); i++) {
        if (samples[i - 1] < through && samples[i] >= through) {
            return i;
        }
    }
    return 0;
}

} // namespace waves

} // namespace arx
