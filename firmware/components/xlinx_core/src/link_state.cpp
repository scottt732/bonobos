// sdks/esp-idf/xlinx/xlinx_core/src/link_state.cpp
#include "xlinx/link_state.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace xlinx {

static constexpr const char *TOUCH = "screen_touch";

LinkState::LinkState(LinkConfig config)
    : _config(std::move(config)), _topics{_config.prefix, _config.device_id}, _counter(_config.boot)
{
}

Outgoing LinkState::will() const
{
    return {_topics.availability(), "offline", true, 1};
}

std::vector<Outgoing> LinkState::on_connected()
{
    _connected = true;
    changed();
    return {
        {_topics.availability(), "online", true, 1},
        {_topics.capability("components"), _config.caps.components, true, 1},
        {_topics.capability("surfaces"), _config.caps.surfaces, true, 1},
        {_topics.capability("metadata"), _config.caps.metadata, true, 1},
    };
}

std::vector<std::string> LinkState::subscriptions() const
{
    return {_topics.state()};
}

void LinkState::on_disconnected()
{
    _connected = false;
    _old = true;
    _ready.clear();
    _merger = StepMerger();
    _selection.forget_turns();
    changed();
}

// Whose scene it is and what it shows, for telling one from the next
static std::string about(const DeviceState &s)
{
    return s.of + ":" + s.scene_type + ":" + (s.gallery ? s.gallery->affordance : s.rows ? s.rows->affordance : s.value ? s.value->affordance : "");
}

static std::optional<Mark> ack_of(const DeviceState &s)
{
    return s.gallery ? s.gallery->ack : s.rows ? s.rows->ack : s.panel ? s.panel->ack : s.value ? s.value->ack : std::nullopt;
}

bool LinkState::on_message(const std::string &topic, const char *data, size_t len)
{
    if (topic != _topics.state()) {
        return false;
    }
    _old = false;
    const std::string before = about(_state);
    const uint32_t acknowledged = _acknowledged;
    std::optional<DeviceState> state;
    if (len <= MAX_MESSAGE) {
        state = parse_device_state(data, len);
    }
    _state = std::move(state).value_or(DeviceState{});
    _state.unreadable = _state.unreadable || (!state && len > 0);
    const std::optional<Mark> mark = ack_of(_state);
    _acknowledged = mark && mark->boot == _counter.boot() ? mark->n : 0;
    // Another scene. If a gesture made here opened it, the turns after that gesture are meant for it. If
    // not, the page opened it by itself, and every turn on its way was meant for the scene before.
    if (about(_state) != before && !(_last_gesture > acknowledged && _last_gesture <= _acknowledged)) {
        _selection.clear();
        _merger = StepMerger();
    }
    const auto follow = [&](int index, const std::optional<Mark> &ack) { _selection.scene(index, ack, _counter.boot()); };
    if (const auto &g = _state.gallery) {
        follow(g->selected_index, g->ack);
    } else if (const auto &r = _state.rows) {
        follow(r->selected_index, r->ack);
    } else if (const auto &v = _state.value) {
        follow(0, v->ack);
    } else if (_state.panel && _state.panel->selected_index >= 0) {
        follow(_state.panel->selected_index, _state.panel->ack);
    } else {
        _selection.clear();
    }
    changed();
    return true;
}

void LinkState::turn(int steps, uint32_t now_ms)
{
    if (steps == 0 || !_connected) {
        return;
    }
    if (const auto &v = _state.value) {
        steps = _pace.steps(steps, v->fast_step / v->step, now_ms);
    }
    _merger.add(steps, now_ms);
    if (_state.gallery || _state.rows || _state.value || (_state.panel && _state.panel->selected_index >= 0)) {
        // Show the move at once; it is numbered when it goes out
        _selection.sent(Selection::UNSENT, steps, now_ms);
    }
    changed();
}

Outgoing LinkState::dial(int steps)
{
    const uint32_t n = _counter.next();
    _selection.renumber(n);
    return {_topics.input(), dial_payload(steps, Mark{_counter.boot(), n}), false, 0};
}

void LinkState::gesture(const char *name, const std::string &target, uint32_t now_ms)
{
    gesture(TOUCH, name, target, now_ms);
}

void LinkState::gesture(const char *component, const char *name, const std::string &target, uint32_t)
{
    if (!_connected || !component || !*component || !name || !*name || (_old && std::strcmp(component, TOUCH) == 0)) {
        return;
    }
    const Mark mark = act();
    if (std::strcmp(component, TOUCH) != 0) {
        _menu_input = mark.n;
    }
    _ready.push_back({_topics.input(), gesture_payload(component, name, target, mark), false, 0});
}

void LinkState::press(const char *component, bool held, uint32_t)
{
    if (!_connected || _old || !component || !*component) {
        return;
    }
    const Mark mark = act();
    _ready.push_back({_topics.input(), press_payload(component, held, mark), false, 0});
}

// The number of a gesture or a press. It means what is shown, so the turns that led there go first.
Mark LinkState::act()
{
    if (auto steps = _merger.flush()) {
        _ready.push_back(dial(*steps));
    }
    _last_gesture = _counter.next();
    return Mark{_counter.boot(), _last_gesture};
}

std::vector<Outgoing> LinkState::tick(uint32_t now_ms)
{
    std::vector<Outgoing> out;
    if (!_connected) {
        return out;
    }
    out.swap(_ready);
    if (auto steps = _merger.take(now_ms)) {
        out.push_back(dial(*steps));
    }
    return out;
}

int LinkState::shown(uint32_t now_ms)
{
    if (_state.gallery) {
        return _selection.shown(0, _state.gallery->last_index(), now_ms);
    }
    if (_state.rows) {
        return _state.rows->items.empty() ? -1 : _selection.shown(0, _state.rows->last_index(), now_ms);
    }
    if (_state.panel && _state.panel->selected_index >= 0) {
        return _selection.shown(0, static_cast<int>(_state.panel->entries.size()) - 1, now_ms);
    }
    return -1;
}

double LinkState::value(uint32_t now_ms)
{
    const auto &v = _state.value;
    return v ? _selection.moved(v->value, v->step, v->min, v->max, now_ms) : 0;
}

uint32_t LinkState::version(uint32_t now_ms)
{
    const int index = shown(now_ms);
    const double number = value(now_ms);
    if (index != _last_shown || number != _last_value) {
        _last_shown = index;
        _last_value = number;
        changed();                          // also when a turn expired
    }
    return _version;
}

LinkState::View LinkState::view(uint32_t now_ms)
{
    View v;
    v.version = version(now_ms);
    v.shown = _last_shown;
    v.value = _last_value;
    v.connected = _connected;
    v.menu_input = _menu_input;
    v.state = _state;
    return v;
}

} // namespace xlinx
