// sdks/esp-idf/xlinx/xlinx_core/src/controls.cpp
#include "xlinx/controls.hpp"

#include <algorithm>
#include <utility>

namespace xlinx {

Button::Event Button::sample(bool down, uint32_t now_ms)
{
    if (down != _down && now_ms - _since >= BOUNCE_MS) {
        _down = down;
        _since = now_ms;
        if (!down) {
            return std::exchange(_done, true) ? Event::None : Event::Press;
        }
        _done = !_holds;
        return _holds ? Event::None : Event::Press;
    }
    if (_down && !_done && now_ms - _since >= HELD_MS) {
        _done = true;
        return Event::Held;
    }
    return Event::None;
}

const char *word(Light light)
{
    switch (light) {
    case Light::Offline: return "offline";
    case Light::Waiting: return "waiting";
    case Light::Ready: return "ready";
    case Light::Refused: return "refused";
    }
    return "";
}

void StatusLight::used(const std::string &control, const LinkState::View &view, uint32_t now_ms)
{
    if (!view.connected || view.engine_gone) {
        return;
    }
    const auto has = [&](const std::vector<std::string> &all) {
        return std::find(all.begin(), all.end(), control.substr(0, control.find('.'))) != all.end();
    };
    const auto &does = view.state.controls;     // Without it only the app knows
    if (!has(view.held_back) && (!does || std::find(does->begin(), does->end(), control) != does->end())) {
        return;
    }
    _refused = true;
    _refused_at = now_ms;
}

Light StatusLight::says(const LinkState::View &view, uint32_t now_ms)
{
    if (const auto &notice = view.state.notice; notice && notice->id != _notice) {
        _notice = notice->id;
        if (!notice->ok) {
            _refused = true;
            _refused_at = now_ms;
        }
    }
    _refused = _refused && now_ms - _refused_at < REFUSED_MS;
    if (!view.connected) {
        return Light::Offline;
    }
    if (_refused) {
        return Light::Refused;
    }
    if (view.sign) {
        return Light::Ready;                // It shows something, which is all that a sign does
    }
    // Without a list, an app is there all the same
    const auto &does = view.state.controls;
    const bool ready = does ? !does->empty() : !view.state.bound_app_id.empty();
    return ready && !view.engine_gone ? Light::Ready : Light::Waiting;
}

bool StatusLight::lit(const LinkState::View &view, uint32_t now_ms)
{
    switch (says(view, now_ms)) {
    case Light::Offline: return now_ms % 1000 < 500;
    case Light::Waiting: return now_ms % 3000 < 60;     // A sign of life, not a lamp
    case Light::Ready: return true;
    case Light::Refused: return (now_ms - _refused_at) % 200 >= 100;
    }
    return false;
}

} // namespace xlinx
