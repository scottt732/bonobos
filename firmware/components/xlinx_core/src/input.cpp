// sdks/esp-idf/xlinx/xlinx_core/src/input.cpp
#include "xlinx/input.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace xlinx {

std::string make_boot_id(uint32_t random)
{
    char text[7];
    std::snprintf(text, sizeof text, "%06x", static_cast<unsigned>(random & 0xFFFFFFu));
    return text;
}

void StepMerger::add(int steps, uint32_t now_ms)
{
    if (steps == 0) {
        return;
    }
    if (!_open) {
        _open = true;
        _since = now_ms;
    }
    _pending += steps;
}

std::optional<int> StepMerger::take(uint32_t now_ms)
{
    if (!_open || now_ms - _since < WINDOW_MS) {
        return std::nullopt;
    }
    return flush();
}

std::optional<int> StepMerger::flush()
{
    _open = false;
    const int steps = _pending;
    _pending = 0;
    if (steps == 0) {
        return std::nullopt;
    }
    return steps;
}

bool Drags::has_other(const std::string &range, const std::string &view) const
{
    return std::any_of(_waiting.begin(), _waiting.end(), [&](const Drag &d) { return d.range == range && d.view != view; });
}

void Drags::put(const std::string &range, const std::string &view, double share, uint32_t now_ms)
{
    const auto at = std::find_if(_waiting.begin(), _waiting.end(), [&](const Drag &d) { return d.range == range; });
    if (at != _waiting.end()) {
        at->share = share;
    } else {
        _waiting.push_back({range, view, share, now_ms});
    }
}

std::vector<Drags::Drag> Drags::take(std::optional<uint32_t> now_ms)
{
    std::vector<Drag> due, rest;
    for (Drag &d : _waiting) {
        const bool is_due = !now_ms || *now_ms - d.since >= StepMerger::WINDOW_MS;
        (is_due ? due : rest).push_back(std::move(d));
    }
    _waiting = std::move(rest);
    return due;
}

int Pace::steps(int detents, double most, uint32_t now_ms)
{
    if (detents == 0) {
        return 0;
    }
    const int way = detents > 0 ? 1 : -1, count = std::abs(detents);
    const double gap = std::min<double>(static_cast<double>(now_ms - _at) / count, SLOW_MS);
    // The other way, or after a rest, starts slowly again; one uneven detent changes little
    _gap = way != _way || gap >= SLOW_MS ? static_cast<double>(SLOW_MS) : (_gap + gap) / 2;
    _way = way;
    _at = now_ms;
    most = std::clamp(most, 1.0, 1000.0);   // It comes from outside, and is multiplied
    const double fast = std::clamp((SLOW_MS - _gap) / (SLOW_MS - FAST_MS), 0.0, 1.0);
    return detents * static_cast<int>(std::lround(1 + (most - 1) * fast * fast));
}

void Selection::sent(uint32_t n, int delta, uint32_t now_ms)
{
    if (n == UNSENT && !_sent.empty() && _sent.back().n == UNSENT && !_sent.back().to) {
        _sent.back().delta += delta;
        _sent.back().at_ms = now_ms;
        return;
    }
    _sent.push_back({n, delta, now_ms});
}

void Selection::placed(double to, uint32_t now_ms)
{
    _sent.assign(1, {UNSENT, 0, now_ms, to});       // Whatever came before leads there, too
}

void Selection::forget_places()
{
    _sent.erase(std::remove_if(_sent.begin(), _sent.end(), [](const Sent &s) { return s.to.has_value(); }), _sent.end());
}

void Selection::scene(int selected_index, const std::optional<Mark> &ack, const std::string &boot)
{
    _base = selected_index;
    if (!ack || ack->boot != boot) {
        return;
    }
    const uint32_t applied = ack->n;
    _sent.erase(std::remove_if(_sent.begin(), _sent.end(), [&](const Sent &s) { return s.n <= applied; }),
                _sent.end());
}

void Selection::expire(uint32_t now_ms)
{
    _sent.erase(std::remove_if(_sent.begin(), _sent.end(),
                               [&](const Sent &s) { return now_ms - s.at_ms >= DISCARD_MS; }),
                _sent.end());
}

double Selection::moved(double from, double step, double lo, double hi, uint32_t now_ms)
{
    expire(now_ms);
    double at = std::clamp(from, lo, hi);
    for (const Sent &s : _sent) {
        at = std::clamp(s.to ? *s.to : at + step * s.delta, lo, hi);
    }
    return at;
}

int Selection::shown(int lo, int hi, uint32_t now_ms)
{
    return hi < lo ? lo : static_cast<int>(moved(_base, 1, lo, hi, now_ms));
}

void Selection::renumber(uint32_t n)
{
    for (Sent &s : _sent) {
        if (s.n == UNSENT) {
            s.n = n;
        }
    }
}

void Selection::clear()
{
    _sent.clear();
    _base = 0;
}

int Stops::turn(const Way &way, int steps)
{
    const double near = way.step / 1000;
    if (_on && (_on->affordance != way.affordance || _on->subject != way.subject || std::abs(_on->value - way.value) > near)) {
        _on.reset();
    }
    if (way.marks.empty()) {
        return steps;
    }
    const int to = steps > 0 ? 1 : -1;
    const auto at = [&](int gone) { return std::clamp(way.value + gone * way.step, way.min, way.max); };
    int gone = 0;
    for (int left = std::abs(steps); left > 0; left--) {
        const bool waits = _on && _on->to == to;
        _on.reset();
        if (waits) {
            continue;
        }
        if (at(gone) == (to > 0 ? way.max : way.min)) {
            break;  // Nothing is behind the end, however often it is turned
        }
        gone += to;
        const double value = at(gone);
        if (std::any_of(way.marks.begin(), way.marks.end(), [&](double mark) { return std::abs(mark - value) <= near; })) {
            _on = On{way.affordance, way.subject, value, to};
        }
    }
    return gone;
}

} // namespace xlinx
