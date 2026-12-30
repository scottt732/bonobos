// sdks/esp-idf/xlinx/xlinx_core/src/dials.cpp
#include "xlinx/dials.hpp"

#include <algorithm>
#include <cmath>

namespace xlinx {

static constexpr uint32_t REST_MS = 2000;       // After so long without a touch, the next one asks again
static constexpr double TOUCH = 0.02;           // Of a fader's way: one at rest trembles

static double value_at(double share, const Dial &dial)
{
    if (share >= 1) {
        return dial.max;
    }
    return std::min(dial.max, dial.min + std::round(share * (dial.max - dial.min) / dial.step) * dial.step);
}

std::optional<double> Slide::ahead() const
{
    return _held && (_due || _waits_for != 0) ? std::optional(_goal) : std::nullopt;
}

void Slide::move(double share, const Dial *dial)
{
    const std::optional<double> before = std::exchange(_place, share);
    if (!dial || !dial->enabled || dial->max <= dial->min) {
        _rest = share;
        return;
    }
    if (!_held && !takes_hold(before, share, *dial)) {
        return;
    }
    if (_bent && (share == 0 || share == 1) && share != _bent->at) {
        _bent.reset();                          // Both are at an end, and go together from there
    }
    const double value = value_at(target(share), *dial);
    // It trembles, and steps are all that counts
    if (std::abs(value - _goal) > dial->step / 1000) {
        _goal = value;
        _due = true;
    }
}

bool Slide::takes_hold(std::optional<double> before, double share, const Dial &dial)
{
    const double there = std::clamp((dial.value - dial.min) / (dial.max - dial.min), 0.0, 1.0);
    const bool passed = before && (*before - there) * (share - there) <= 0;
    const bool reached = passed || std::abs(value_at(share, dial) - dial.value) <= dial.step / 2;
    if (!reached || dial.unknown) {
        // It may be what the hardware says by itself, or a hand that moved it while it had to reach the value
        const double rest = dial.takes_hold == TakesHold::PICKUP ? share : _rest.value_or(share);
        _rest = rest;
        if (std::abs(share - rest) < TOUCH) {
            return false;
        }
        if (dial.takes_hold == TakesHold::SCALED) {
            _bent = Bend{rest, there};
        }
    }
    _held = true;
    _goal = dial.value;
    _due = dial.unknown;                        // Nobody knows it, so it is news also where it is what stands for that
    return true;
}

double Slide::target(double share) const
{
    if (!_bent) {
        return share;
    }
    const auto [at, value] = *_bent;
    return share > at ? value + (1 - value) * (share - at) / (1 - at) : share < at ? value * share / at : value;
}

void Slide::hear(const Dial *dial, bool same, uint32_t applied)
{
    if (!dial || !dial->enabled || !same) {
        let_go();
        return;
    }
    if (applied >= _waits_for) {
        _waits_for = 0;
    }
    // Somebody else changed it, unless what the hand did is only on its way
    if (_held && !ahead() && !dial->unknown && std::abs(dial->value - _goal) > dial->step * 1.001) {
        let_go();
    }
}

std::optional<double> Slide::take(uint32_t now_ms, bool always)
{
    if (_waits_for != 0 && now_ms - _sent_at >= Selection::DISCARD_MS) {
        _waits_for = 0;                         // Nothing would ever acknowledge what got lost
    }
    if (!_due || (_waits_for != 0 && !always)) {
        return std::nullopt;
    }
    _due = false;
    return _place ? std::optional(target(*_place)) : std::nullopt;
}

void Slide::sent(uint32_t n, uint32_t now_ms)
{
    _waits_for = n;
    _sent_at = now_ms;
}

void Slide::let_go()
{
    _held = _due = false;
    _waits_for = 0;
    _rest = _place;
    _bent.reset();
}

Dials::Dials(std::vector<Adjuster> board) : _board(std::move(board))
{
    for (const Adjuster &a : _board) {
        if (a.has_place) {
            _slides[a.id];
        }
    }
}

bool Dials::has(const std::string &control) const
{
    return std::any_of(_board.begin(), _board.end(), [&](const Adjuster &a) { return a.id == control; });
}

const Dial *Dials::dial_of(const std::string &control) const
{
    const auto found = _dials.find(control);
    return found == _dials.end() ? nullptr : &found->second;
}

void Dials::hear(std::optional<DialsState> said, const std::string &boot)
{
    DialsState now = std::move(said).value_or(DialsState{});
    const uint32_t applied = now.ack && now.ack->boot == boot ? now.ack->n : 0;
    const std::map<std::string, Dial> before = std::move(_dials);
    const bool same_binding = now.binding_id == _binding;
    _binding = std::move(now.binding_id);
    _dials.clear();
    for (const Adjuster &a : _board) {
        if (const auto found = now.dials.find(a.id); found != now.dials.end()) {
            _dials[a.id] = std::move(found->second);
        }
        const Dial *dial = dial_of(a.id);
        const auto was = before.find(a.id);
        const bool same = same_binding && dial && was != before.end() && dial->affordance == was->second.affordance &&
                          dial->subject == was->second.subject;
        if (!dial || !dial->enabled || !same) {
            _turned.erase(a.id);                // Meant for something else, or nothing would ever acknowledge them
        }
        if (const auto turned = _turned.find(a.id); turned != _turned.end()) {
            turned->second.ahead.scene(0, now.ack, boot);
        }
        if (const auto slide = _slides.find(a.id); slide != _slides.end()) {
            slide->second.hear(dial, same, applied);
        }
    }
}

void Dials::turn(const std::string &control, int detents, uint32_t now_ms)
{
    const Dial *dial = dial_of(control);
    if (!dial || detents == 0 || _slides.count(control)) {
        return;
    }
    if (dial->needs_permission) {
        ask(control, *dial, "delta", detents > 0 ? 1 : -1, 0, now_ms);
    }
    if (!dial->enabled) {
        return;
    }
    Turned &one = _turned[control];
    const double value = one.ahead.moved(dial->value, dial->step, dial->min, dial->max, now_ms);
    const int steps = one.stops.turn({dial->affordance, dial->subject, value, dial->min, dial->max, dial->step, dial->marks},
                                     one.pace.steps(detents, dial->fast_step / dial->step, now_ms));
    if (steps == 0) {
        return;
    }
    one.merger.add(steps, now_ms);
    one.ahead.sent(Selection::UNSENT, steps, now_ms);
}

void Dials::move(const std::string &control, double share, uint32_t now_ms, bool connected)
{
    const auto slide = _slides.find(control);
    if (slide == _slides.end() || !std::isfinite(share)) {
        return;
    }
    share = std::clamp(share, 0.0, 1.0);
    const std::optional<double> before = slide->second.fader().place;
    // Without a connection it is only remembered: the value may be another by then
    const Dial *dial = connected ? dial_of(control) : nullptr;
    slide->second.move(share, dial);
    // The first place may be what the hardware says by itself
    if (!dial || !dial->needs_permission || !before) {
        return;
    }
    const auto last = _touched.find(control);
    if (std::abs(share - (last == _touched.end() ? *before : last->second.place)) >= TOUCH) {
        ask(control, *dial, "value", share, share, now_ms);
    }
}

// Once for each touch
void Dials::ask(const std::string &control, const Dial &dial, const char *what, double amount, double place, uint32_t now_ms)
{
    const auto last = _touched.find(control);
    if (last == _touched.end() || now_ms - last->second.at >= REST_MS) {
        _questions.push_back({control, what, amount, dial.affordance, dial.subject});
    }
    _touched[control] = {now_ms, place};
}

std::vector<Dials::Input> Dials::turns(std::optional<uint32_t> now_ms)
{
    std::vector<Input> due;
    for (const Adjuster &a : _board) {
        const Dial *dial = dial_of(a.id);
        const auto turned = _turned.find(a.id);
        if (!dial || turned == _turned.end()) {
            continue;
        }
        StepMerger &merger = turned->second.merger;
        if (const auto steps = now_ms ? merger.take(*now_ms) : merger.flush()) {
            due.push_back({a.id, "delta", static_cast<double>(*steps), dial->affordance, dial->subject});
        }
    }
    return due;
}

std::vector<Dials::Input> Dials::places(uint32_t now_ms, bool always)
{
    std::vector<Input> due;
    for (const Adjuster &a : _board) {
        const Dial *dial = dial_of(a.id);
        const auto slide = _slides.find(a.id);
        if (!dial || slide == _slides.end()) {
            continue;
        }
        if (const auto place = slide->second.take(now_ms, always)) {
            due.push_back({a.id, "value", *place, dial->affordance, dial->subject});
        }
    }
    return due;
}

void Dials::sent(const std::string &control, uint32_t n, uint32_t now_ms)
{
    if (const auto slide = _slides.find(control); slide != _slides.end()) {
        slide->second.sent(n, now_ms);
    } else if (const auto turned = _turned.find(control); turned != _turned.end()) {
        turned->second.ahead.renumber(n);
    }
}

void Dials::forget_turns()
{
    _turned.clear();
    _questions.clear();
    for (auto &[id, slide] : _slides) {
        slide.let_go();
    }
}

double Dials::value(const std::string &control, const Dial &dial, uint32_t now_ms)
{
    if (const auto slide = _slides.find(control); slide != _slides.end()) {
        return slide->second.ahead().value_or(dial.value);
    }
    const auto turned = _turned.find(control);
    return turned == _turned.end() ? dial.value
                                   : turned->second.ahead.moved(dial.value, dial.step, dial.min, dial.max, now_ms);
}

bool Dials::has_moved(uint32_t now_ms)
{
    bool moved = false;
    for (const auto &[id, dial] : _dials) {
        const double now = value(id, dial, now_ms);
        moved = std::exchange(_drawn[id], now) != now || moved;
    }
    return moved;
}

std::map<std::string, Dial> Dials::shown(uint32_t now_ms)
{
    std::map<std::string, Dial> shown = _dials;
    for (auto &[id, dial] : shown) {
        const double now = value(id, dial, now_ms);
        if (now != dial.value && dial.other_unit) {
            dial.says = dial.other_unit->words(now);
        } else if (now != dial.value && !dial.says.empty()) {
            dial.assumed = true;            // The app's words are still those of the value before
        }
        dial.value = now;
    }
    return shown;
}

std::map<std::string, Fader> Dials::faders() const
{
    std::map<std::string, Fader> faders;
    for (const auto &[id, slide] : _slides) {
        faders[id] = slide.fader();
    }
    return faders;
}

} // namespace xlinx
