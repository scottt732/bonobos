// sdks/esp-idf/xlinx/xlinx_core/src/link_state.cpp
#include "xlinx/link_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

namespace xlinx {

static constexpr const char *TOUCH = "screen_touch";
static constexpr const char *DIAL = "dial";
static constexpr uint32_t PAGE_MS = 500;
static constexpr uint32_t DONE_MS = 2000;       // The engine waits longer for an answer
static constexpr size_t MOST_ANSWERED = 8, MOST_APPLIED = 16, MOST_ASKED = 16;

static bool is_one_of(const std::vector<std::string> &names, const char *name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

LinkState::LinkState(LinkConfig config)
    : _config(std::move(config)), _board(_config.caps), _topics{_config.prefix, _config.device_id}, _counter(_config.boot),
      _dials(_config.caps.adjusts)
{
}

Outgoing LinkState::will() const
{
    return {_topics.availability(), "offline", true, 1};
}

std::vector<Outgoing> LinkState::on_connected()
{
    _connected = true;
    _trouble = nullptr;
    changed();
    return {
        {_topics.availability(), "online", true, 1},
        {_topics.capability("components"), _config.caps.components, true, 1},
        {_topics.capability("surfaces"), _config.caps.surfaces, true, 1},
        {_topics.capability("metadata"), _config.caps.metadata, true, 1},
        // Always, and after "online": what the broker still has may be from before, or from other firmware
        page(),
    };
}

bool LinkState::draws(const std::string &json)
{
    auto caps = json.empty() ? std::optional(_board) : with_program(_board, json);
    if (!caps) {
        return false;
    }
    const auto say = [&](const char *kind, std::string &now, std::string &then) {
        if (now != then) {
            now = std::move(then);
            if (_connected) {               // Else on_connected() says it
                _ready.push_back({_topics.capability(kind), now, true, 1});
            }
        }
    };
    say("components", _config.caps.components, caps->components);
    say("surfaces", _config.caps.surfaces, caps->surfaces);
    return true;
}

Outgoing LinkState::page()
{
    _page_due = _page_soon = false;
    return {_topics.page(), page_payload(_readings, _offers, _applied, ++_page_seq, _config.boot), true, 1};
}

void LinkState::readings(std::vector<Reading> readings)
{
    _readings = std::move(readings);
    look_at_page();
}

void LinkState::look_at_page()
{
    std::string reads = page_payload(_readings, _offers, _applied, 0, _config.boot);
    if (reads != _page) {
        _page = std::move(reads);
        _page_due = true;
    }
}

void LinkState::offers(std::vector<Offer> offers)
{
    _said_offers = std::move(offers);
    look_ahead();
    look_at_page();
}

// How it will be once all that waits is done: the next one goes on from there
void LinkState::look_ahead()
{
    _offers = _said_offers;
    for (const Asked &asked : _asked) {
        for (Offer &offer : _offers) {
            if (offer.id == asked.offer && offer.kind == Offer::Kind::Switch) {
                offer.on = asked.on;
            } else if (offer.id == asked.offer && offer.kind == Offer::Kind::Number) {
                offer.value = asked.value;
            } else if (offer.id == asked.offer && offer.kind == Offer::Kind::Choice) {
                offer.selected = asked.option;
            }
        }
    }
}

std::vector<LinkState::Asked> LinkState::asked()
{
    return std::exchange(_asked, {});
}

void LinkState::done(const Asked &asked, bool ok)
{
    finish(asked, ok ? nullptr : "op.failed");
}

void LinkState::refuse(const Asked &asked, const std::string &why)
{
    finish(asked, "op.failed", why);
}

void LinkState::finish(const Asked &asked, const char *error_key, const std::string &text)
{
    const auto it = std::find_if(_in_hand.begin(), _in_hand.end(), [&](const InHand &h) { return h.correlation == asked.correlation; });
    if (it == _in_hand.end()) {
        return;                             // The connection broke since, or it took too long: nobody waits for it
    }
    _in_hand.erase(it);
    if (error_key) {
        look_ahead();                       // It isn't as it was asked to be
    }
    answer(asked.correlation, error_key, text);
}

// A caller that forgets done() would keep the page back for good, with all that the board measures
void LinkState::give_up(uint32_t now_ms)
{
    std::vector<std::string> late;
    for (InHand &one : _in_hand) {
        if (!one.since) {
            one.since = now_ms;
        } else if (now_ms - *one.since >= DONE_MS) {
            late.push_back(one.correlation);
        }
    }
    for (const std::string &id : late) {
        _asked.erase(std::remove_if(_asked.begin(), _asked.end(), [&](const Asked &a) { return a.correlation == id; }), _asked.end());
        _in_hand.erase(std::remove_if(_in_hand.begin(), _in_hand.end(), [&](const InHand &h) { return h.correlation == id; }),
                       _in_hand.end());
        look_ahead();                       // It isn't as it was asked to be
        answer(id, "op.failed");
    }
}

void LinkState::answer(const std::string &correlation, const char *error_key, const std::string &text)
{
    _answered.emplace_back(correlation, answer_payload(error_key, text));
    if (_answered.size() > MOST_ANSWERED) {
        _answered.erase(_answered.begin());
    }
    _ready.push_back({_topics.answer(correlation), _answered.back().second, false, 1});
    look_at_page();
    _page_soon = true;
}

void LinkState::operate(const Operation &operation)
{
    const std::string &id = operation.correlation;
    if (std::any_of(_in_hand.begin(), _in_hand.end(), [&](const InHand &h) { return h.correlation == id; })) {
        return;
    }
    const auto before = std::find_if(_answered.begin(), _answered.end(), [&](const auto &a) { return a.first == id; });
    if (before != _answered.end()) {        // It came twice, or its answer got lost
        _ready.push_back({_topics.answer(id), before->second, false, 1});
        return;
    }
    if (operation.input && !operation.device.empty()) {
        _applied.erase(std::remove_if(_applied.begin(), _applied.end(), [&](const auto &a) { return a.first == operation.device; }),
                       _applied.end());
        _applied.emplace_back(operation.device, *operation.input);
        if (_applied.size() > MOST_APPLIED) {
            _applied.erase(_applied.begin());
        }
    }
    const size_t had = _asked.size();
    const char *wrong = take(operation);
    if (wrong || _asked.size() == had) {
        answer(id, wrong);
    } else {
        _in_hand.push_back({id, {}});
    }
}

// Why not, or null. What is to be done is in _asked then, unless it is so already. If that is only assumed, it is done again
const char *LinkState::take(const Operation &operation)
{
    const auto it = std::find_if(_offers.begin(), _offers.end(), [&](const Offer &o) { return o.id == operation.offer; });
    if (it == _offers.end()) {
        return "op.unknown_affordance";
    }
    if (_asked.size() >= MOST_ASKED) {
        return "op.busy";
    }
    Asked asked{it->id, false, 0, operation.correlation};
    if (it->kind == Offer::Kind::Button) {
        if (operation.op != "invoke") {
            return "op.unsupported";
        }
    } else if (it->kind == Offer::Kind::Switch) {
        if (operation.op != "flip") {
            return "op.unsupported";
        }
        if (!operation.on) {                // Never just the other way: who asked may have seen an old state
            return "op.bad_args";
        }
        if (it->on == operation.on && !it->assumed) {
            return nullptr;
        }
        it->on = operation.on;              // For the next one. offers() says how it really is
        asked.on = *operation.on;
    } else if (it->kind == Offer::Kind::Choice) {
        if (operation.op != "choose") {
            return "op.unsupported";
        }
        if (operation.option.empty()) {
            return "op.bad_args";
        }
        if (std::none_of(it->options.begin(), it->options.end(), [&](const auto &o) { return o.id == operation.option; })) {
            return "op.unknown_option";
        }
        if (it->selected == operation.option && !it->assumed) {
            return nullptr;
        }
        it->selected = asked.option = operation.option;
    } else {
        double value = 0;
        if (operation.op == "set" && operation.value) {
            value = *operation.value;
        } else if (operation.op == "nudge" && operation.delta && it->value) {
            value = *it->value + *operation.delta * it->step;
        } else {
            return operation.op == "set" || operation.op == "nudge" ? "op.bad_args" : "op.unsupported";
        }
        if (it->step > 0) {
            value = it->min + std::floor((value - it->min) / it->step + 0.5) * it->step;
        }
        it->value = asked.value = std::clamp(value, it->min, std::max(it->min, it->max));
    }
    _asked.push_back(std::move(asked));
    return nullptr;
}

std::vector<std::string> LinkState::subscriptions() const
{
    std::vector<std::string> topics{_topics.state()};
    if (hears_dials()) {
        topics.push_back(_topics.dials());
    }
    if (_config.offers) {
        topics.push_back(_topics.operations() + "+");
    }
    if (_config.caps.follows) {
        topics.push_back(_topics.follows());
    }
    if (hears_engines()) {
        topics.push_back(_topics.engines());
    }
    if (!_config.caps.means.empty()) {
        topics.push_back(_topics.engines_web());
    }
    return topics;
}

void LinkState::on_disconnected()
{
    const bool was_in = std::exchange(_connected, false);
    _old = true;
    _engines.clear();   // If one is cleared while we are away, nothing comes to say so
    _follows.reset();
    heard_anew();
    _ready.clear();
    _beside.clear();
    _asked.clear();                         // Nothing is done later than it was asked for
    _in_hand.clear();
    _dials.forget_turns();
    _merger = StepMerger();
    _drags.clear();
    _places.clear();
    _selection.forget_turns();
    if (_ahead) {
        take_back();
    }
    if (was_in) {                           // Each try that fails ends here, too
        changed();
    }
}

void LinkState::on_trouble(const char *key)
{
    // Each try to connect says the same again
    if (const Trouble *trouble = find_trouble(key); trouble != _trouble) {
        _trouble = trouble;
        changed();
    }
}

// Whose scene it is and what it shows, for telling one from the next
static std::string about(const DeviceState &s)
{
    if (const Range *range = s.panel ? s.panel->edited() : nullptr) {
        return s.of + ":edit:" + range->affordance + ":" + range->subject;
    }
    return s.of + ":" + s.scene_type + ":" + (s.gallery ? s.gallery->affordance : s.rows ? s.rows->affordance : s.value ? s.value->affordance + ":" + s.value->subject : "");
}

// The range in a row of its panel, or null
static const Range *row_of(const DeviceState &s, const std::string &affordance, const std::optional<std::string> &subject = {})
{
    if (s.panel) {
        for (const PanelEntry &entry : s.panel->entries) {
            if (entry.range && entry.range->affordance == affordance && (!subject || entry.range->subject == *subject)) {
                return &*entry.range;
            }
        }
    }
    return nullptr;
}

static std::optional<Mark> ack_of(const DeviceState &s)
{
    return s.gallery ? s.gallery->ack : s.rows ? s.rows->ack : s.panel ? s.panel->ack : s.value ? s.value->ack : std::nullopt;
}

bool LinkState::on_engine(const std::string &topic, const char *data, size_t len)
{
    if (const std::string id = _topics.engine_of(topic, "availability"); !id.empty()) {
        Engine &engine = _engines[id];
        engine.online = len == 0 ? std::nullopt : std::optional(data && std::string(data, len) == "online");
        // An older one may come back in its place. What the next one understands, it says before it is online.
        if (!engine.online.value_or(false)) {
            engine.knows_means = false;
        }
        return true;
    }
    if (const std::string id = _topics.engine_of(topic, "web"); !id.empty()) {
        _engines[id].knows_means = data && len <= MAX_MESSAGE && understands(data, len, "means");
        return true;
    }
    return false;
}

// Every engine that is there hears what is sent, so one that doesn't know it is enough
bool LinkState::means_understood() const
{
    bool any = false;
    for (const auto &[id, engine] : _engines) {
        if (engine.online.value_or(false)) {
            if (!engine.knows_means) {
                return false;
            }
            any = true;
        }
    }
    return any;
}

bool LinkState::holds_back(const std::string &control) const
{
    const auto &means = _config.caps.means;
    return std::find(means.begin(), means.end(), control) != means.end() && !means_understood();
}

// A button whose name isn't on this page. An engine from before this would give its press another job
bool LinkState::has_nothing(const std::string &button) const
{
    return is_one_of(_config.caps.named, button.c_str()) && _buttons.count(button) == 0;
}

bool LinkState::on_message(const std::string &topic, const char *data, size_t len, bool retained)
{
    if (const std::string start = _topics.operations(); topic.compare(0, start.size(), start) == 0) {
        if (_connected && _config.offers && !retained && len <= MAX_MESSAGE) {
            if (const auto operation = parse_operation(topic.substr(start.size()), data, len)) {
                operate(*operation);
            }
        }
        return true;
    }
    if (hears_engines() && on_engine(topic, data, len)) {
        heard_anew();
        changed();
        return true;
    }
    if (_config.caps.follows && topic == _topics.follows()) {
        _follows = len <= MAX_MESSAGE ? parse_follows(data, len) : std::nullopt;
        heard_anew();
        return true;
    }
    if (hears_dials() && topic == _topics.dials()) {
        auto said = len <= MAX_MESSAGE ? parse_dials(data, len) : std::nullopt;
        _buttons.clear();
        for (const std::string &id : _config.caps.named) {
            if (said && said->buttons.count(id) > 0) {
                _buttons[id] = std::move(said->buttons[id]);
            }
        }
        _dials.hear(std::move(said), _counter.boot());
        changed();
        return true;
    }
    if (topic != _topics.state()) {
        return false;
    }
    on_state(data, len);
    return true;
}

void LinkState::on_state(const char *data, size_t len)
{
    _old = false;
    const std::string before = about(_state);
    const uint32_t acknowledged = _acknowledged;
    auto state = std::make_unique<DeviceState>();       // Too large for the stack of the task that messages come on
    if (!(len <= MAX_MESSAGE && parse_device_state(data, len, *state))) {
        state->unreadable = len > 0;
        _said.reset();
    } else {
        _said = std::make_shared<const std::string>(data, len);
    }
    _state = std::move(*state);
    const std::optional<Mark> mark = ack_of(_state);
    _acknowledged = mark && mark->boot == _counter.boot() ? mark->n : 0;
    stay_ahead();
    // Another scene. If a gesture made here opened it, the turns after that gesture are meant for it. If
    // not, the page opened it by itself, and every turn on its way was meant for the scene before.
    const bool another = about(_state) != before;
    if (another) {
        _stops.forget();
        _selection.forget_places();
    }
    _places.erase(std::remove_if(_places.begin(), _places.end(), [this](const Place &p) {
        return (p.n != Selection::UNSENT && p.n <= _acknowledged) || !row_of(_state, p.range, p.subject);
    }), _places.end());
    if (another && !_ahead && !(_last_gesture > acknowledged && _last_gesture <= _acknowledged)) {
        _selection.clear();
        _merger = StepMerger();
    }
    if (_state.view != _view && _connected) {  // Turns that wait were made for the scene before, and go with its view
        send_waiting();
    }
    _view = _state.view;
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
}

void LinkState::turn(int steps, uint32_t now_ms)
{
    if (steps == 0 || !_connected || holds_back(DIAL)) {
        return;
    }
    const auto along = [&](const auto &v, double begin) {
        const double value = _selection.moved(begin, v.step, v.min, v.max, now_ms);
        const int paced = _pace.steps(steps, v.fast_step / v.step, now_ms);
        return _stops.turn({v.affordance, v.subject, value, v.min, v.max, v.step, v.marks}, paced);
    };
    // From where nobody knows, no turn leads anywhere. It is sent as it was made: a person may ask why nothing came of it
    const bool nowhere = _state.value && _state.value->unknown;
    if (const auto &v = _state.value) {
        steps = nowhere ? steps : along(*v, v->value);
    } else if (const Range *range = _state.panel ? _state.panel->edited() : nullptr) {
        steps = along(*range, from(*range));
    }
    if (steps == 0) {
        return;
    }
    put_drags(std::nullopt, _ready);        // It goes on from where a finger has left it
    _merger.add(steps, now_ms);
    if (!nowhere && (_state.gallery || _state.rows || _state.value || (_state.panel && _state.panel->selected_index >= 0))) {
        // Show the move at once; it is numbered when it goes out
        _selection.sent(Selection::UNSENT, steps, now_ms);
    }
    changed();
}

void LinkState::turn(const std::string &control, int steps, uint32_t now_ms)
{
    if (_dials.has(control)) {
        if (_connected) {
            _dials.turn(control, steps, now_ms);
            changed();
        }
    } else if (control == DIAL) {
        turn(steps, now_ms);
    } else if (steps != 0 && _connected && !control.empty() && !holds_back(control)) {
        _beside[control].add(steps, now_ms);
    }
}

void LinkState::move(const std::string &control, double share, uint32_t now_ms)
{
    _dials.move(control, share, now_ms, _connected);
    changed();
}

Outgoing LinkState::dial(int steps)
{
    const uint32_t n = _counter.next();
    _selection.renumber(n);
    return {_topics.input(), turn_payload(DIAL, steps, Mark{_counter.boot(), n}, _view), false, 0};
}

Outgoing LinkState::beside(const std::string &control, int steps)
{
    return {_topics.input(), turn_payload(control.c_str(), steps, Mark{_counter.boot(), _counter.next()}, _view), false, 0};
}

Outgoing LinkState::adjust(const Dials::Input &input)
{
    const auto &[control, what, amount, range, subject] = input;
    const Mark mark{_counter.boot(), _counter.next()};
    return {_topics.input(), adjust_payload(control.c_str(), what, amount, range, subject, mark, _view), false, 0};
}

void LinkState::adjust(const std::vector<Dials::Input> &inputs, uint32_t now_ms, std::vector<Outgoing> &out)
{
    for (const Dials::Input &input : inputs) {
        out.push_back(adjust(input));
        _dials.sent(input.control, _counter.last(), now_ms);
    }
}

void LinkState::gesture(const char *name, const std::string &target, uint32_t now_ms)
{
    gesture(TOUCH, name, target, now_ms);
}

void LinkState::gesture(const char *component, const char *name, const std::string &target, uint32_t now_ms, const std::string &item,
                        const std::string &hit)
{
    if (!_connected || !component || !*component || !name || !*name || (_old && std::strcmp(component, TOUCH) == 0)) {
        return;
    }
    const Mark mark = act(now_ms);
    if (std::strcmp(component, TOUCH) != 0) {
        _menu_input = mark.n;
    } else if (is_one_of(_config.caps.back_gestures, name) || (target.empty() && std::strcmp(name, "tap") == 0)) {
        end_change(mark.n, now_ms);
    } else if (_state.panel && std::strcmp(name, "tap") == 0) {
        const auto &entries = _state.panel->entries;
        const auto hit_entry = std::find_if(entries.begin(), entries.end(), [&](const PanelEntry &e) { return e.id == target; });
        if (hit_entry != entries.end()) {
            go_ahead(static_cast<int>(hit_entry - entries.begin()), mark.n, now_ms);
        }
    }
    _ready.push_back({_topics.input(), gesture_payload(component, name, {target, item, hit, _state.subject}, mark, _view, has_read()), false, 0});
}

void LinkState::drag(const std::string &range, double share, const std::string &view, uint32_t now_ms)
{
    if (!_connected || _old || range.empty() || view.empty() || !std::isfinite(share)) {
        return;
    }
    send_waiting();
    if (_drags.has_other(range, view)) {
        put_drags(std::nullopt, _ready);
    }
    share = std::clamp(share, 0.0, 1.0);
    _drags.put(range, view, share, now_ms);
    if (const auto &v = _state.value; v && v->affordance == range && !v->unknown && v->step > 0) {
        _selection.placed(v->min + std::round(share * (v->max - v->min) / v->step) * v->step, now_ms);
        changed();
    } else if (const Range *row = row_of(_state, range); row && row->step > 0) {
        if (row == _state.panel->edited()) {
            _selection.forget_turns();      // They lead there, too
        }
        place(*row, row->min + std::round(share * (row->max - row->min) / row->step) * row->step, now_ms);
        changed();
    }
}

const LinkState::Place *LinkState::place_of(const Range &range) const
{
    const auto at = std::find_if(_places.begin(), _places.end(), [&](const Place &p) { return p.range == range.affordance && p.subject == range.subject; });
    return at == _places.end() ? nullptr : &*at;
}

void LinkState::place(const Range &range, double to, uint32_t now_ms)
{
    const Place now{range.affordance, range.subject, std::clamp(to, range.min, std::max(range.min, range.max)), Selection::UNSENT, now_ms};
    if (const Place *was = place_of(range)) {
        _places[static_cast<size_t>(was - _places.data())] = now;
    } else {
        _places.push_back(now);
    }
}

double LinkState::from(const Range &range) const
{
    const Place *place = place_of(range);
    return place ? place->to : range.value;
}

void LinkState::put_drags(std::optional<uint32_t> now_ms, std::vector<Outgoing> &out)
{
    for (const Drags::Drag &d : _drags.take(now_ms)) {
        const uint32_t n = _counter.next();
        if (_state.value && _state.value->affordance == d.range) {
            _selection.renumber(n);
        }
        for (Place &place : _places) {
            place.n = place.range == d.range && place.n == Selection::UNSENT ? n : place.n;
        }
        out.push_back({_topics.input(), drag_payload(TOUCH, d.range, d.share, {_counter.boot(), n}, d.view), false, 0});
    }
}

bool LinkState::has_read() const
{
    return !_view.empty() && _read == _view && _state.panel &&
           std::any_of(_state.panel->entries.begin(), _state.panel->entries.end(), [](const PanelEntry &e) { return e.read_first; });
}

void LinkState::press(const char *component, bool held, uint32_t now_ms)
{
    if (!_connected || _old || !component || !*component || holds_back(component) || has_nothing(component)) {
        return;
    }
    const Mark mark = act(now_ms);
    if (!held && _state.panel && is_one_of(_config.caps.selects, component)) {
        go_ahead(shown(now_ms), mark.n, now_ms);
    } else if (!held && is_one_of(_config.caps.backs, component)) {
        end_change(mark.n, now_ms);
    }
    _ready.push_back({_topics.input(), press_payload(component, held, _state.subject, mark, _view, has_read()), false, 0});
}

// The entry was used. If that begins or ends a change in its row, what the dial does next is meant for that, and the
// engine's word for it takes a moment.
void LinkState::go_ahead(int index, uint32_t n, uint32_t now_ms)
{
    Panel &panel = *_state.panel;
    // One entry alone is always changed, and one without a highlight is never
    if (index < 0 || static_cast<size_t>(index) >= panel.entries.size() || panel.selected_index < 0 || panel.entries.size() < 2) {
        return;
    }
    const PanelEntry &entry = panel.entries[static_cast<size_t>(index)];
    const bool ends = panel.editing && index == panel.selected_index;
    const bool begins = !ends && entry.range && entry.enabled;
    if (!begins && !panel.editing) {
        return;
    }
    const Panel said = _ahead ? _ahead->said : panel;
    if (panel.editing) {
        Range &range = *panel.entries[static_cast<size_t>(panel.selected_index)].range;
        range.value = value(now_ms);
        if (const Place *place = place_of(range)) {     // What was turned after a finger went on from there
            _places[static_cast<size_t>(place - _places.data())].to = range.value;
        }
    }
    _ahead = Ahead{n, now_ms, entry.id, begins, said};
    panel.selected_index = index;
    panel.editing = begins;
    _selection.clear();
    _selection.scene(index, std::nullopt, _counter.boot());
    _merger = StepMerger();
    changed();
}

void LinkState::end_change(uint32_t n, uint32_t now_ms)
{
    if (_state.panel && _state.panel->editing) {
        go_ahead(_state.panel->selected_index, n, now_ms);
    }
}

void LinkState::take_back()
{
    _state.panel = std::move(_ahead->said);
    _ahead.reset();
    _selection.clear();
    _selection.scene(_state.panel->selected_index, std::nullopt, _counter.boot());
}

// A scene from before the engine has heard of it doesn't take it back
void LinkState::stay_ahead()
{
    if (!_ahead) {
        return;
    }
    const auto entry = [this]() -> int {
        if (_acknowledged >= _ahead->n || !_state.panel) {
            return -1;
        }
        const auto &entries = _state.panel->entries;
        const auto at = std::find_if(entries.begin(), entries.end(), [this](const PanelEntry &e) { return e.id == _ahead->entry; });
        return at == entries.end() || (_ahead->editing && !(at->range && at->enabled)) ? -1 : static_cast<int>(at - entries.begin());
    }();
    if (entry < 0) {
        _ahead.reset();
        return;
    }
    _ahead->said = *_state.panel;
    _state.panel->selected_index = entry;
    _state.panel->editing = _ahead->editing;
}

// The number of a gesture or a press. It means what is shown, so the turns that led there go first.
void LinkState::send_waiting()
{
    if (auto steps = _merger.flush()) {
        _ready.push_back(dial(*steps));
    }
    for (auto &[control, merger] : _beside) {
        if (auto steps = merger.flush()) {
            _ready.push_back(beside(control, *steps));
        }
    }
}

Mark LinkState::act(uint32_t now_ms)
{
    send_waiting();
    put_drags(std::nullopt, _ready);
    adjust(_dials.turns(std::nullopt), now_ms, _ready);
    adjust(_dials.places(now_ms, true), now_ms, _ready);
    _last_gesture = _counter.next();
    return Mark{_counter.boot(), _last_gesture};
}

std::vector<Outgoing> LinkState::tick(uint32_t now_ms)
{
    std::vector<Outgoing> out;
    if (!_connected) {
        return out;
    }
    give_up(now_ms);
    out.swap(_ready);
    // Not while something is being done: how it is then is only what was asked for
    if (_page_due && _in_hand.empty() && (_page_soon || !_page_at || now_ms - *_page_at >= PAGE_MS)) {
        out.push_back(page());
        _page_at = now_ms;
    }
    if (auto steps = _merger.take(now_ms)) {
        out.push_back(dial(*steps));
    }
    adjust(_dials.turns(now_ms), now_ms, out);
    for (auto &[control, merger] : _beside) {
        if (auto steps = merger.take(now_ms)) {
            out.push_back(beside(control, *steps));
        }
    }
    put_drags(now_ms, out);
    adjust(_dials.places(now_ms), now_ms, out);
    for (const Dials::Input &question : _dials.questions()) {
        out.push_back(adjust(question));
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
        return _state.panel->editing ? _state.panel->selected_index
                                     : _selection.shown(0, static_cast<int>(_state.panel->entries.size()) - 1, now_ms);
    }
    return -1;
}

double LinkState::value(uint32_t now_ms)
{
    const auto moved = [&](const auto &v, double begin) { return _selection.moved(begin, v.step, v.min, v.max, now_ms); };
    if (_state.value) {
        return moved(*_state.value, _state.value->value);
    }
    const Range *range = _state.panel ? _state.panel->edited() : nullptr;
    return range ? moved(*range, from(*range)) : 0;
}

uint32_t LinkState::version(uint32_t now_ms)
{
    if (_ahead && now_ms - _ahead->at_ms >= Selection::DISCARD_MS) {
        take_back();                        // The engine never said so
        changed();
    }
    const size_t places = _places.size();
    _places.erase(std::remove_if(_places.begin(), _places.end(), [&](const Place &p) { return now_ms - p.at_ms >= Selection::DISCARD_MS; }), _places.end());
    if (_places.size() != places) {
        changed();
    }
    const int index = shown(now_ms);
    const double number = value(now_ms);
    const bool dials_moved = _dials.has_moved(now_ms);
    if (index != _last_shown || number != _last_value || dials_moved) {
        _last_shown = index;
        _last_value = number;
        changed();                          // also when a turn expired
    }
    return _version;
}

// None: nobody knows anything now
const Follows *LinkState::known() const
{
    if (!_connected || !_follows) {
        return nullptr;
    }
    // The message is retained, and an engine that has gone can't take it back
    const auto by = _engines.find(_follows->engine);
    return by != _engines.end() && by->second.online == true ? &*_follows : nullptr;
}

void LinkState::heard_anew()
{
    ++_heard;
    const Follows *now = known();
    _tally.hear(now ? now->counts : std::map<std::string, Count>{});
}

std::map<std::string, Heard> LinkState::heard() const
{
    const Follows *now = known();
    return now ? now->heard : std::map<std::string, Heard>{};
}

std::optional<std::map<std::string, Heard>> LinkState::heard(uint32_t &seen) const
{
    if (seen == _heard) {
        return std::nullopt;
    }
    seen = _heard;
    return heard();
}

std::string LinkState::View::marked_item() const
{
    if (!state.gallery) {
        return "";
    }
    const int index = shown - state.gallery->window_start;
    if (index < 0 || static_cast<size_t>(index) >= state.gallery->items.size()) {
        return "";
    }
    const GalleryItem &item = state.gallery->items[static_cast<size_t>(index)];
    return item.on ? item.id : "";
}

LinkState::View LinkState::view(uint32_t now_ms)
{
    View v;
    v.version = version(now_ms);
    v.shown = _last_shown;
    v.value = _last_value;
    v.connected = _connected;
    v.trouble = _trouble;
    v.menu_input = _menu_input;
    v.dials = _dials.shown(now_ms);
    v.faders = _dials.faders();
    v.buttons = _buttons;
    v.state = _state;
    if (v.state.panel && !_places.empty()) {
        for (PanelEntry &entry : v.state.panel->entries) {
            if (const Place *place = entry.range ? place_of(*entry.range) : nullptr) {
                entry.range->ahead = place->to;
            }
        }
    }
    v.said = _said;
    // One that was never heard of may only be out of reach for this login, so nothing is concluded from that
    const auto is = [this](bool there) {
        return std::any_of(_engines.begin(), _engines.end(), [there](const auto &e) { return e.second.online == there; });
    };
    v.engine_gone = is(false) && !is(true);
    // The scene is retained, and an engine that has gone can't take it back. An older one doesn't say who it is
    if (const auto &sign = _state.sign; sign && _config.caps.sign && _connected && !_old) {
        const auto by = _engines.find(sign->engine);
        if (sign->engine.empty() ? is(true) : by != _engines.end() && by->second.online == true) {
            v.sign = sign;
        }
    }
    if (!means_understood()) {
        v.held_back = _config.caps.means;
    }
    return v;
}

} // namespace xlinx
