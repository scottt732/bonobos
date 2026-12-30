#include "../core.hpp"
#include "../letters.hpp"
#include "../sizes.hpp"

#include "lvgl_private.h"       // When an input was, and where a finger is that LVGL asks about: it knows both and has no function for them
#include <algorithm>
#include <climits>
#include <map>
#include <cmath>
#include <cstdlib>

namespace arx {

static constexpr uint32_t LET_GO_MS = 8000;

// --- Lifetime -----------------------------------------------------------------------------------------------------

Alive::~Alive()
{
    _life->alive = false;
    if (--_life->refs == 0) {
        delete _life;
    }
}

int Alive::_late = 0;

void Alive::retire()
{
    _life->alive = false;
    if (_calls == 0) {
        free();
    }
}

void Alive::free()
{
    if (_waits) {
        return;
    }
    if (_late > 0 && lv_async_call(freed, this) == LV_RESULT_OK) {
        _waits = true;
        return;
    }
    delete this;
}

void Alive::freed(void *self)
{
    auto *one = static_cast<Alive *>(self);
    one->_waits = false;
    if (one->_calls == 0) {     // Otherwise LVGL went on inside of a call, and the end of that frees it
        delete one;
    }
}

Alive::Busy::~Busy()
{
    if (--_one._calls == 0 && !_one._life->alive) {
        _one.free();
    }
}

AnyRef::AnyRef(Alive *to) : AnyRef(to ? to->_life : nullptr)
{
}

AnyRef::AnyRef(Alive::Life *life) : _life(life)
{
    if (_life) {
        _life->refs++;
    }
}

AnyRef::~AnyRef()
{
    if (_life && --_life->refs == 0) {
        delete _life;
    }
}

// --- Tween --------------------------------------------------------------------------------------------------------

void Tween::step(void *self, int32_t at)
{
    auto *tween = static_cast<Tween *>(self);
    tween->_value = tween->_from + (tween->_to - tween->_from) * static_cast<float>(at) / 1024;
    if (tween->_owner.alive()) {
        tween->_owner.animated(*tween);
    }
}

void Tween::stop()
{
    lv_anim_delete(this, step);
}

void Tween::jump(float to)
{
    stop();
    _value = _to = to;
    if (_owner.alive()) {
        _owner.animated(*this);
    }
}

void Tween::go(float to, uint32_t ms, bool springy)
{
    if (ms == 0 || to == _value || !_owner.alive()) {
        jump(to);
        return;
    }
    if (to == _to && lv_anim_get(this, step)) {
        return;
    }
    _from = _value;
    _to = to;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, this);
    lv_anim_set_exec_cb(&anim, step);
    lv_anim_set_values(&anim, 0, 1024);
    lv_anim_set_duration(&anim, ms);
    lv_anim_set_path_cb(&anim, springy ? lv_anim_path_overshoot : lv_anim_path_ease_out);
    lv_anim_start(&anim);       // Replaces the one that is running
}

// --- Inside -------------------------------------------------------------------------------------------------------

void Inside::gone(lv_event_t *e)
{
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) {
        static_cast<Inside *>(lv_event_get_user_data(e))->_obj = nullptr;
    }
}

void Inside::forget()
{
    if (_obj) {
        lv_obj_remove_event_cb_with_user_data(_obj, gone, this);
        _obj = nullptr;
    }
}

Inside &Inside::operator=(lv_obj_t *obj)
{
    forget();
    _obj = obj;
    if (_obj) {
        lv_obj_add_event_cb(_obj, gone, LV_EVENT_DELETE, this);
    }
    return *this;
}

// --- Component ----------------------------------------------------------------------------------------------------

Component::Component(lv_obj_t *parent, std::string id, std::string label) : _id(std::move(id)), _label(std::move(label))
{
    _stage = Stage::of(parent);
    if (!_stage) {
        std::abort();      // There has to be a stage first
    }
    _stage_there.emplace(*_stage);
    _obj = plain(parent);
    lv_obj_remove_flag(_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(_obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);    // Or LVGL skips DRAW_POST when only the focus mark is redrawn
    lv_obj_add_event_cb(_obj, on_event, LV_EVENT_ALL, this);
}

void Component::begin(int width)
{
    _measuring = false;
    _made = true;
    _stage->add(this);
    const Component *in = inside_of();
    _enabled = !_off && (!in || in->_enabled);
    restyled();
    if (!_enabled) {
        pass_on();
    }
    set_width(width);
    lv_obj_refresh_ext_draw_size(_obj);
}

Component *Component::of(lv_obj_t *obj)
{
    const uint32_t count = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < count; i++) {
        lv_event_dsc_t *dsc = lv_obj_get_event_dsc(obj, i);
        if (lv_event_dsc_get_cb(dsc) == on_event) {
            return static_cast<Component *>(lv_event_dsc_get_user_data(dsc));
        }
    }
    return nullptr;
}

const Theme &Component::theme() const
{
    return _stage->theme();
}

uint32_t Component::behind() const
{
    for (lv_obj_t *obj = lv_obj_get_parent(_obj); obj && obj != _stage->root(); obj = lv_obj_get_parent(obj)) {
        const Component *one = of(obj);
        if (one && one->_paints_behind) {
            return one->_ground;
        }
    }
    return theme().colors().background.color;
}

void Component::set_label(std::string label)
{
    if (label != _label) {
        _label = std::move(label);
        relabeled();
        parts_renamed();
        resize();
        changed();
    }
}

const Component *Component::inside_of() const
{
    for (lv_obj_t *obj = _obj ? lv_obj_get_parent(_obj) : nullptr; obj; obj = lv_obj_get_parent(obj)) {
        if (const Component *one = of(obj)) {
            return one;
        }
    }
    return nullptr;
}

const std::string &Component::why_disabled() const
{
    for (const Component *one = this; one && !_enabled; one = one->inside_of()) {
        if (one->_off && !one->_why_disabled.empty()) {
            return one->_why_disabled;          // The nearest that says one: what is disabled by itself without a reason has that of what it is in
        }
    }
    return _why_disabled;
}

void Component::look_around()
{
    const Component *in = inside_of();
    const bool enabled = !_off && (!in || in->_enabled);
    if (enabled != std::exchange(_enabled, enabled)) {
        enabled_changed();
        if (!enabled) {
            lost();
        }
    }
    invalidate();
    changed();
}

// From the outside in. Any of them may take others away
void Component::pass_on()
{
    std::vector<Ref<Component>> all;
    const std::function<void(lv_obj_t *)> look = [&](lv_obj_t *in) {
        for (uint32_t i = 0; i < lv_obj_get_child_count(in); i++) {
            lv_obj_t *child = lv_obj_get_child(in, static_cast<int32_t>(i));
            if (Component *one = of(child)) {
                all.push_back(one);
            }
            look(child);
        }
    };
    if (_obj) {
        look(_obj);
    }
    for (const Ref<Component> &one : all) {
        if (one) {
            one->look_around();
        }
    }
}

void Component::set_enabled(bool enabled, std::string why)
{
    why = enabled ? std::string() : std::move(why);
    if (enabled == _off || why != _why_disabled) {
        const Busy busy(*this);
        const bool was = _enabled;
        _off = !enabled;
        _why_disabled = std::move(why);
        look_around();
        if (_enabled != was) {
            pass_on();
        }
        if (_made) {
            _stage->changed();  // Which lets go of it, and may delete it
        }
    }
}

void Component::set_disabled_parts(std::vector<DisabledPart> parts)
{
    const auto same = [](const DisabledPart &a, const DisabledPart &b) { return a.part == b.part && a.why == b.why; };
    if (std::equal(parts.begin(), parts.end(), _parts_off.begin(), _parts_off.end(), same)) {
        return;
    }
    const Busy busy(*this);
    _parts_off = std::move(parts);
    parts_changed();
    drop_parts();
    invalidate();
    changed();
    if (_made) {
        _stage->changed();              // Which lets go of what is held there
    }
}

void Component::set_part_names(std::vector<PartName> names)
{
    const auto same = [](const PartName &a, const PartName &b) { return a.part == b.part && a.name == b.name && a.letter == b.letter; };
    if (std::equal(names.begin(), names.end(), _part_names.begin(), _part_names.end(), same)) {
        return;
    }
    const Busy busy(*this);
    _part_names = std::move(names);
    parts_renamed();
    invalidate();
    changed();
}

static const PartName *named_in(const std::vector<PartName> &names, const std::string &part)
{
    const auto found = std::find_if(names.begin(), names.end(), [&](const PartName &one) { return one.part == part; });
    return found == names.end() ? nullptr : &*found;
}

std::string Component::heard_name(const std::string &part, const std::string &otherwise) const
{
    const PartName *own = named_in(_part_names, part);
    return own && !own->name.empty() ? own->name : otherwise;
}

std::string Component::written_name(const std::string &part, const std::string &otherwise) const
{
    const PartName *own = named_in(_part_names, part);
    return own ? own->name : otherwise;
}

std::string Component::letter_for(const std::string &part, const std::string &otherwise) const
{
    const PartName *own = named_in(_part_names, part);
    if (!own || (own->letter.empty() && own->name.empty())) {
        return otherwise;
    }
    if (!own->letter.empty()) {
        return own->letter;
    }
    size_t first = 0;
    next_letter(own->name.data(), own->name.size(), first);
    return own->name.substr(0, first);
}

void Component::set_marked_part(std::string part, bool held)
{
    held = held && !part.empty();
    if (part != _marked || held != _marked_held) {
        _marked = std::move(part), _marked_held = held;
        if (_obj) {
            lv_obj_refresh_ext_draw_size(_obj);
        }
        invalidate();
    }
}

void Component::paint_mark(Painter &p, const PartMark &mark, bool held) const
{
    const Box box = mark.box;
    if (mark.on_light && theme().skin.one_bit()) {
        const bool tiny = theme().metrics.tiny;
        const int width = tiny ? 1 : theme().px(held ? 4 : 2);
        held || !tiny ? p.frame(box.inset(-width - (tiny ? 1 : theme().px(3))), 0, 0, width) : p.rect({box.x, box.y - 2, box.w, 1}, 0, 0);
        return;
    }
    int in = tight(box) ? focus_room(theme(), held) : 0;                // So that it lies on the edge of what has it, where beside that it would be cut off
    if (in && theme().skin.one_bit()) {                                 // White on a white edge is nothing. So it lies inside of that, on a dark line of its own
        const int edge = theme().px(2), gap = theme().px(3);
        p.frame(box.inset(edge), 0, 0, 3 * gap);
        in += edge + gap;
    }
    p.focus(box.inset(in), LV_MAX(0, mark.radius - in), held);
}

const DisabledPart *Component::off(const std::string &part) const
{
    for (const DisabledPart &one : _parts_off) {
        if (one.part == part) {
            return &one;
        }
    }
    return nullptr;
}

void Component::say_off(Affordance &one, const std::string &part) const
{
    if (const DisabledPart *off = this->off(part)) {
        one.enabled = false;
        one.why_disabled = off->why.empty() ? one.why_disabled : off->why;
    }
}

void Component::paint_part(Painter &p, bool can, Box box, const std::function<void()> &how) const
{
    const States &states = theme().skin.states;
    const int before = p.opa;
    if (!can && _enabled && states.disabled_opa) {
        p.opa = states.disabled_opa;
    }
    how();
    p.opa = before;
    if (!can && _enabled && !states.disabled_opa) {
        p.veil(box);
    }
}

void Component::paint_whole_part(Painter &p, bool can, Box box, const std::function<void()> &how) const
{
    const States &states = theme().skin.states;
    how();
    if (!can && _enabled) {
        states.disabled_opa ? p.rect(box, 0, behind(), 100 - states.disabled_opa) : p.veil(box);
    }
}

void Component::finger_has(int part)
{
    if (_pressed) {
        hand_has(part);
    }
}

void Component::hand_has(int part)
{
    if (!has_finger(part)) {
        _in_finger.push_back(part);
    }
}

void Component::outdated(int part)
{
    _said.erase(std::remove_if(_said.begin(), _said.end(), [&](const auto &one) { return one.first == part; }), _said.end());
}

void Component::hand_gone(int part)
{
    _in_finger.erase(std::remove(_in_finger.begin(), _in_finger.end(), part), _in_finger.end());
    const auto at = std::find_if(_said.begin(), _said.end(), [&](const auto &one) { return one.first == part; });
    if (at != _said.end()) {
        const std::function<void()> how = std::move(at->second);
        _said.erase(at);
        how();
    }
}

bool Component::has_finger(int part) const
{
    return std::find(_in_finger.begin(), _in_finger.end(), part) != _in_finger.end();
}

bool Component::waits(int part, std::function<void()> said)
{
    if (!has_finger(part)) {
        return false;
    }
    outdated(part);
    _said.emplace_back(part, std::move(said));
    return true;
}

void Component::finger_gone()
{
    _in_finger.clear();
    const std::vector<std::pair<int, std::function<void()>>> said = std::exchange(_said, {});
    for (const auto &[part, how] : said) {
        how();                          // Which calls nobody back
    }
    if (const Component *in = said.empty() ? nullptr : inside_of(); in && in->_obj) {
        lv_obj_invalidate(in->_obj);    // A strip writes the level of its fader
    }
}

void Component::set_changed(bool here)
{
    if (here != _changed_here) {
        _changed_here = here;
        invalidate();
        changed();
    }
}

void Component::set_now(std::string now)
{
    if (now != _now) {
        _now = std::move(now);
        resize();
        changed();
    }
}

std::string Component::now_words() const
{
    const std::string words = reason_words("changed_elsewhere"), all = filled_in(words, {{"now", _now}});
    return all == words ? words + " " + _now : all;
}

int Component::below() const
{
    return _now.empty() || says_now() ? 0 : sizes::NOW_LINE.of(theme());
}

// A field has room for these beside its label. All others get a dot at their corner and a line below
void Component::paint_form(Painter &p) const
{
    if (says_now()) {
        return;
    }
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    if (const int high = below()) {
        const int pad = tiny ? 0 : LV_MIN(t.px(18), bounds().w / 8);
        p.text(t.fonts.small, now_words(), {pad, bounds().h, bounds().w - 2 * pad, high}, Align::Left, readable(t.colors().muted, behind()));
    }
    if (_changed_here) {
        const int radius = sizes::FIELD_DOT.of(t) / 2, at = tiny ? 1 : t.px(3);
        p.disc(at, at, radius + (tiny ? 1 : t.px(3)), behind());
        p.disc(at, at, radius, readable(t.colors().primary.color, behind(), 3));
    }
}

void Component::set_learning(bool learning)
{
    if (learning != _learning) {
        _learning = learning;
        invalidate();
        changed();
    }
}

void Component::assign(std::string to)
{
    if (to != _assigned) {
        _assigned = std::move(to);
        changed();
    }
    set_learning(false);
}

void Component::set_hidden(bool hidden)
{
    if (_obj && lv_obj_has_flag(_obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        lv_obj_set_flag(_obj, LV_OBJ_FLAG_HIDDEN, hidden);
        if (hidden) {
            lost();
        }
        changed();
        if (_made) {
            _stage->changed();
        }
    }
}

bool Component::offered() const
{
    for (lv_obj_t *obj = _obj; obj; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) {
            return false;
        }
    }
    return _obj != nullptr;
}

Result Component::operate(const std::string &id, const Operation &operation)
{
    const Busy busy(*this);
    return makes_sense(operation) ? perform(id, operation) : Result::BadArguments;
}

void Component::remove()
{
    if (_obj) {
        lv_obj_delete(_obj);        // Which deletes this
    }
}

void Component::set_width(int width)
{
    _wanted_width = width;
    resize();
}

void Component::set_touchable(bool touchable)
{
    _touchable = touchable;
    if (_obj) {
        lv_obj_set_flag(_obj, LV_OBJ_FLAG_CLICKABLE, touchable);
    }
}

void Component::let_through(bool lets)
{
    _lets_through = lets;
    make_room_for_finger();
}

// --- What a finger gets -------------------------------------------------------------------------------------------

Box Component::for_finger(Box box) const
{
    const Theme &t = theme();
    if (t.metrics.tiny || t.metrics.input == Input::DialOnly || box.w <= 0 || box.h <= 0) {
        return box;
    }
    const int least = t.control(Size::Small), w = LV_MAX(least, box.w), h = LV_MAX(least, box.h);
    return {box.x - (w - box.w) / 2, box.y - (h - box.h) / 2, w, h};
}

// From a point to the nearest one in a box, as a square
static int64_t far_from(const Box &box, int x, int y)
{
    const int64_t dx = LV_MAX(0, LV_MAX(box.x - x, x - box.right() + 1)), dy = LV_MAX(0, LV_MAX(box.y - y, y - box.bottom() + 1));
    return dx * dx + dy * dy;
}

int Component::finger_stop(int x, int y) const
{
    const int count = stops();
    int best = -1;
    int64_t far = 0;
    for (int i = 0; i < count; i++) {
        const Box box = stop_box(i);
        if (box.contains(x, y)) {
            return i;
        }
        const int64_t away = for_finger(box).contains(x, y) ? far_from(box, x, y) : -1;
        if (away >= 0 && (best < 0 || away < far)) {
            best = i, far = away;
        }
    }
    return best;
}

// What a finger beside it gets of it, as the square of how far that is. 0: it is in it. -1: nothing
int64_t Component::finger_far(lv_point_t at) const
{
    if (!_obj || !_touchable || !stops() || !offered()) {
        return -1;
    }
    lv_area_t area;
    lv_obj_get_coords(_obj, &area);
    const Box own = {area.x1, area.y1, lv_area_get_width(&area), lv_area_get_height(&area)};
    if (own.contains(at.x, at.y)) {
        return 0;
    }
    if (_lets_through) {
        return -1;
    }
    if (stops() == 1) {
        return for_finger(own).contains(at.x, at.y) ? far_from(own, at.x, at.y) : -1;
    }
    const int on = finger_stop(at.x - own.x, at.y - own.y);
    return on < 0 ? -1 : LV_MAX(1, far_from(stop_box(on), at.x - own.x, at.y - own.y));
}

// What is smaller than a finger, such as a switch of a channel, or has parts that are, gets what is beside it as well, but for what is somebody else's
void Component::make_room_for_finger()
{
    if (!_obj) {
        return;
    }
    const Theme &t = theme();
    const int least = t.metrics.tiny || t.metrics.input == Input::DialOnly || !_touchable || _lets_through ? 0 : t.control(Size::Small);
    const bool grows = least && (stops() > 1 || (stops() == 1 && LV_MIN(_width, _height) < least));
    lv_obj_set_ext_click_area(_obj, grows ? least / 2 : 0);
    lv_obj_set_flag(_obj, LV_OBJ_FLAG_ADV_HITTEST, grows || _lets_through);
}

bool Component::finger_near(lv_point_t at) const
{
    const int64_t far = finger_far(at);
    bool before = true;                         // Of two that are as near it is for the one that was made first
    for (const Component *one : far < 0 ? std::vector<Component *>{} : _stage->_all) {
        if (one == this) {
            before = false;
            continue;
        }
        bool around = !one->_obj;
        for (lv_obj_t *obj = lv_obj_get_parent(_obj); obj && !around; obj = lv_obj_get_parent(obj)) {
            around = obj == one->_obj;
        }
        const int64_t away = around ? -1 : one->finger_far(at);         // What this is in is behind it
        if (away >= 0 && (away < far || (away == far && before))) {
            return false;
        }
    }
    return far >= 0;
}

void Component::resize()
{
    if (!_obj || _measuring) {
        return;
    }
    _measuring = true;
    int width = _wanted_width;
    if (width == FILL) {
        // The layout tells the real width later, and then this is measured again
        width = lv_obj_get_content_width(lv_obj_get_parent(_obj));
        if (width <= 0) {
            width = theme().metrics.column();
        }
    }
    const Extent extent = measure(width);
    lv_obj_set_width(_obj, _wanted_width == FILL ? lv_pct(100) : extent.w);
    lv_obj_set_height(_obj, extent.h + below());
    if (extent.w > 0 && extent.h > 0 && extent.w < LV_COORD_MAX && extent.h < LV_COORD_MAX) {
        _width = extent.w;
        _height = extent.h + below();
    }
    _measuring = false;
    make_room_for_finger();
    invalidate();
}

void Component::invalidate()
{
    if (_obj) {
        lv_obj_invalidate(_obj);
    }
}

void Component::invalidate(Box box)
{
    if (_obj) {
        lv_area_t area;
        lv_obj_get_coords(_obj, &area);
        area = {area.x1 + box.x, area.y1 + box.y, area.x1 + box.x + box.w - 1, area.y1 + box.y + box.h - 1};
        lv_obj_invalidate_area(_obj, &area);
    }
}

void Component::changed()
{
    if (_obj && _made) {        // While it is being made nobody knows it yet
        _stage->note();
        if (held() && stops() == 0) {
            _stage->let_go();   // There is nothing left of it to hold
        }
    }
}

void Component::call_secretly(const std::function<void(const std::string &)> &callback, const std::string &secret)
{
    if (callback && alive()) {
        const Busy busy(*this);
        const std::function<void(const std::string &)> told = callback;
        std::string copy = secret;
        _telling++;
        told(copy);
        _telling--;
        letters::wipe(copy);
    }
}

bool Component::take_dial(int stop, bool hold)
{
    return _stage->focus(this, stop, hold);
}

bool Component::has_dial() const
{
    return _stage->focused() == this && _stage->usable(*this);
}

Affordance Component::about(Kind kind) const
{
    Affordance one;
    one.id = _id;
    one.label = _label;
    one.kind = kind;
    one.enabled = _enabled;
    one.why_disabled = why_disabled();
    one.changed = _changed_here;
    one.now = _now;
    one.learning = _learning;
    one.assigned = _assigned;
    for (lv_obj_t *obj = _obj; obj; obj = lv_obj_get_parent(obj)) {
        const Component *around = of(obj);
        if (around && around->together()) {
            one.together = around->_id;
            break;
        }
    }
    return one;
}

// A part that can't be changed any more isn't the finger's either: what the app says of it counts from now on. If the finger drags nothing else it is lost, or it would take the part beside that one
void Component::drop_parts()
{
    const std::vector<int> had = _in_finger;
    for (const int part : had) {
        if (part_is_off(part)) {
            hand_gone(part);
        }
    }
    if (had.size() && _in_finger.empty() && _dragging) {
        const Alive::Late late;
        lose_touch();
    }
}

int Component::focused_stop() const
{
    return _stage->focused() == this && _stage->shows_focus() && _stage->_drawing < 2 ? _stage->focused_stop() : -1;
}

bool Component::held() const
{
    return _stage->focused() == this && _stage->held() && _stage->_drawing < 3;
}

bool Component::taken_before() const
{
    return held() && (_dragging || !_stage->without_dial());
}

int Component::room_beside(int x) const
{
    lv_area_t own, all;
    if (!_obj || !_stage->root()) {
        return LV_COORD_MAX;
    }
    lv_obj_get_coords(_obj, &own), lv_obj_get_coords(_stage->root(), &all);
    return LV_MAX(0, LV_MIN(own.x1 + x - all.x1, all.x2 - own.x1 - x));
}

// In a page there is always room above and below, as that scrolls
bool Component::tight(const Box &stop) const
{
    const Theme &t = theme();
    lv_area_t own, all;
    if (t.metrics.tiny || !_obj || !_stage->root()) {
        return false;
    }
    lv_obj_get_coords(_obj, &own), lv_obj_get_coords(_stage->root(), &all);
    int room = LV_MIN(own.x1 + stop.x - all.x1, all.x2 + 1 - own.x1 - stop.right());
    if (!page_around(_obj)) {
        room = LV_MIN(room, LV_MIN(own.y1 + stop.y - all.y1, all.y2 + 1 - own.y1 - stop.bottom()));
    }
    return room < focus_room(t, true);
}

bool Component::alone() const
{
    const std::vector<Stage::Stop> all = _stage->stops_now();
    return std::all_of(all.begin(), all.end(), [&](const Stage::Stop &one) { return one.on == this || !one.usable; });
}

uint8_t Component::state() const
{
    uint8_t state = 0;
    if (!_enabled) {
        state |= DISABLED;
    }
    if (_pressed && !_dragging) {
        state |= PRESSED;
    }
    if (focused_stop() >= 0) {
        state |= held() ? FOCUSED | HELD : FOCUSED;
    }
    return state;
}

int Component::stop_radius(int stop) const
{
    return theme().control_radius(stop_box(stop).h);
}

void Component::tapped(int x, int y)
{
    const int count = stops();
    if (count == 0) {
        _stage->tapped_beside();
        return;
    }
    if (!_enabled) {
        return;
    }
    const int stop = count == 1 ? 0 : finger_stop(x, y);
    if (stop < 0 || !can_use(stop)) {
        return;
    }
    if (take_dial(stop, holds()) && !holds()) {
        activate(stop);
    }
}

void Component::clicked(int stop)
{
    if (take_dial(stop, holds()) && !holds()) {
        activate(stop);
    }
}

// Something covered it, or it can't be used any more
void Component::lose_touch()
{
    const Busy busy(*this);
    _lost = true;
    _pressed = _dragging = false;
    _stage->_touched = _stage->_touched == this ? nullptr : _stage->_touched;
    if (_obj) {
        lv_obj_add_flag(_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER));
        invalidate();
        touch({Touch::Cancel, 0, 0, 0, 0});
    }
    finger_gone();
}

void Component::press_event(lv_event_code_t code)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    const Busy busy(*_stage);
    if (code != LV_EVENT_PRESSED && _pressed && !_stage->usable(*this)) {
        lose_touch();           // By LVGL alone, so that nobody said so
    }
    if (code != LV_EVENT_PRESSED && _lost) {
        return;
    }
    // A driver that keeps what happened says when it was, which is before LVGL asked for it. Otherwise it is when LVGL asked
    const lv_timer_t *asked = lv_indev_get_read_timer(indev);
    _stage->_moment = {indev->timestamp, asked && static_cast<int32_t>(indev->timestamp - asked->last_run) < 0};
    lv_point_t at;
    lv_indev_get_point(indev, &at);
    lv_area_t area;
    lv_obj_get_coords(_obj, &area);
    if (code == LV_EVENT_PRESSED) {
        _down = at;
        _pressed = _enabled;
        _lost = false;
        _in_finger.clear();
        if (_stage->_by_keys && _stage->theme().metrics.no_dial) {
            _stage->_by_keys = false;   // From here on it is a finger
            _stage->redraw_focus();
        }
        _stage->_touched = _pressed ? this : nullptr;
        _dragging = false;
        _pressed_stop = 0, _on_stop = false;
        if (stops() > 1) {
            const int on = finger_stop(at.x - area.x1, at.y - area.y1);
            _pressed_stop = LV_MAX(0, on), _on_stop = on >= 0;
        }
        if (stops()) {
            invalidate();
        }
    }
    Touch now = {Touch::Down, static_cast<int>(at.x - area.x1), static_cast<int>(at.y - area.y1), static_cast<int>(at.x - _down.x),
                 static_cast<int>(at.y - _down.y)};
    switch (code) {
    case LV_EVENT_PRESSED:
        if (_enabled) {
            touch(now);
        }
        break;
    case LV_EVENT_PRESSING:
        now.phase = Touch::Drag;
        if (_enabled && _pressed && (_dragging || LV_MAX(LV_ABS(now.dx), LV_ABS(now.dy)) > 6) && touch(now) && !_dragging && _pressed && alive()) {
            _dragging = true;       // From now on the page under it stays where it is
            lv_obj_remove_flag(_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER));
            _stage->_by_mouse = indev == _stage->_mouse;
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: {
        const bool dragged = _dragging;
        _pressed = false;
        _stage->_touched = _stage->_touched == this ? nullptr : _stage->_touched;
        if (stops()) {
            invalidate();
        }
        lv_obj_add_flag(_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER));
        now.phase = code == LV_EVENT_RELEASED && dragged ? Touch::Up : Touch::Cancel;
        if (_enabled) {
            touch(now);
        }
        finger_gone();
        break;
    }
    case LV_EVENT_CLICKED:
        // Who slides off what they came down on takes that back. LVGL would press it all the same
        if (!_dragging && !_lost && (Box{0, 0, _width, _height}.contains(now.x, now.y) || (stops() > 1 ? finger_stop(now.x, now.y) >= 0 : for_finger({0, 0, _width, _height}).contains(now.x, now.y))) && !(_on_stop && _pressed_stop < stops() && !for_finger(stop_box(_pressed_stop)).contains(now.x, now.y))) {
            _stage->_by_mouse = false;          // A click chose what the dial is for
            const int on = stops() > 1 ? finger_stop(now.x, now.y) : 0;
            const Box box = on < 0 ? Box{} : stops() > 1 ? stop_box(on) : Box{0, 0, _width, _height};
            if (box.w > 0 && box.h > 0) {       // Beside a part that is smaller than a finger, it is on that
                now.x = LV_CLAMP(box.x, now.x, box.right() - 1), now.y = LV_CLAMP(box.y, now.y, box.bottom() - 1);
            }
            tapped(now.x, now.y);
        }
        break;
    default:
        break;
    }
}

// LVGL is in the middle of deleting, so an app can't be called now. What it still has to hear waits for the next round
static void tell_later(std::function<void()> owed)
{
    auto *kept = new std::function<void()>(std::move(owed));
    const auto tell = [](void *kept) {
        const std::unique_ptr<std::function<void()>> owed(static_cast<std::function<void()> *>(kept));
        (*owed)();
    };
    if (lv_async_call(tell, kept) != LV_RESULT_OK) {
        delete kept;
    }
}

void Component::handle(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    switch (code) {
    case LV_EVENT_DELETE:
        if (std::function<void()> owed = owes()) {
            tell_later(std::move(owed));
        }
        _stage->remove(this);
        _obj = nullptr;
        _pressed = _dragging = false;
        retire();       // Frees it after this call
        break;
    case LV_EVENT_HIT_TEST:
        if (_obj) {
            auto *asked = static_cast<lv_hit_test_info_t *>(lv_event_get_param(e));
            lv_area_t area;
            lv_obj_get_coords(_obj, &area);
            const int x = asked->point->x - area.x1, y = asked->point->y - area.y1;
            asked->res = asked->res && (Box{0, 0, lv_area_get_width(&area), lv_area_get_height(&area)}.contains(x, y) ? takes(x, y) : finger_near(*asked->point));
        }
        break;
    case LV_EVENT_REFR_EXT_DRAW_SIZE:
        if (_obj) {
            lv_event_set_ext_draw_size(e, reach());
        }
        break;
    case LV_EVENT_SIZE_CHANGED:
        if (_obj && !_measuring) {
            const int width = lv_obj_get_width(_obj);
            if (width != _width && width > 0) {
                _measuring = true;
                _width = width;
                const Extent extent = measure(width);
                lv_obj_set_height(_obj, extent.h + below());
                _measuring = false;
            }
            _height = lv_obj_get_height(_obj);
            make_room_for_finger();
        }
        break;
    case LV_EVENT_DRAW_MAIN:
    case LV_EVENT_DRAW_POST: {
        if (!_obj) {
            break;
        }
        lv_area_t area;
        lv_obj_get_coords(_obj, &area);
        _width = lv_area_get_width(&area);
        _height = lv_area_get_height(&area);
        Painter p(lv_event_get_layer(e), theme(), area);
        const bool unseen = _stage->unseen() && !(typed_into() && _stage->focused() == this);
        const std::optional<PartMark> marked = _marked.empty() ? std::nullopt : part_mark(_marked);
        const int outer = std::exchange(_stage->_drawing, marked ? 3 : !unseen ? 1 : _pressed ? 2 : 3);     // While a finger is on it, it may look held. With a mark that somebody else gave it, it has no other
        const int stop = focused_stop();
        const States &states = theme().skin.states;
        if (code == LV_EVENT_DRAW_MAIN) {
            if (stop >= 0 && held() && states.held_fills && !marks_focus()) {
                const int by = focus_reach(theme()) / 2;
                p.rect(stop_box(stop).inset(-by), stop_radius(stop) + by, mix(behind(), theme().colors().focus, 16));
            }
            p.opa = !_enabled && states.disabled_opa ? states.disabled_opa : 100;
            paint(p);
        } else {
            paint_after(p);
            if (!_enabled && states.disabled_opa == 0) {
                p.veil(bounds());
            }
            if (stop >= 0 && !marks_focus()) {
                paint_mark(p, mark_of(stop), held());
            }
            if (marked) {
                paint_mark(p, *marked, _marked_held);
            }
            paint_form(p);
            if (_learning) {
                if (theme().skin.one_bit()) {           // So that they are seen on something white as well
                    p.frame(bounds(), 0, 0, theme().metrics.tiny ? 1 : theme().px(4));
                }
                p.dashes(bounds(), theme().skin.one_bit() ? 0xFFFFFF : learning_color(theme(), behind()), theme().metrics.tiny ? 1 : theme().px(4));
            }
        }
        _stage->_drawing = outer;
        break;
    }
    case LV_EVENT_PRESSED:
    case LV_EVENT_PRESSING:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_CLICKED:
        if (_obj && _touchable) {
            press_event(code);
        }
        break;
    default:
        break;
    }
}

void Component::on_event(lv_event_t *e)
{
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) {
        return;         // From something inside it
    }
    auto *self = static_cast<Component *>(lv_event_get_user_data(e));
    const Busy busy(*self);
    self->handle(e);
}

// --- Stage --------------------------------------------------------------------------------------------------------

Ref<Stage> Stage::create(lv_obj_t *root, const Theme &theme)
{
    return Ref<Stage>(new Stage(root, theme));
}

Stage::Stage(lv_obj_t *root, const Theme &theme) : _root(root), _theme(theme)
{
    for (lv_indev_t *one = lv_indev_get_next(nullptr); one && theme.metrics.no_dial; one = lv_indev_get_next(one)) {
        if (lv_indev_get_type(one) == LV_INDEV_TYPE_ENCODER) {
            LV_LOG_WARN("There is an encoder, and the app says that there is no dial: Metrics::no_dial");
        }
    }
    _scopes.push_back({root, 0, {}});
    // Others can't see that a value is held, so it doesn't come first. It is done if something was left
    _registry.on_back([this] {
        if (_scopes.size() < 2) {
            return false;
        }
        const uint32_t key = _scopes.back().key;
        const Ref<Stage> self(this);
        const Busy busy(*this);
        const auto close = _scopes.back().close;
        close();
        return !self || std::none_of(_scopes.begin(), _scopes.end(), [&](const Scope &scope) { return scope.key == key; });
    });
    lv_obj_add_event_cb(root, on_event, LV_EVENT_ALL, this);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(_root, lv_color_hex(_theme.colors().background.color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_root, LV_OPA_COVER, LV_PART_MAIN);
}

Stage::~Stage() = default;

Stage *Stage::of(lv_obj_t *inside)
{
    for (lv_obj_t *obj = inside; obj; obj = lv_obj_get_parent(obj)) {
        const uint32_t count = lv_obj_get_event_count(obj);
        for (uint32_t i = 0; i < count; i++) {
            lv_event_dsc_t *dsc = lv_obj_get_event_dsc(obj, i);
            if (lv_event_dsc_get_cb(dsc) == on_event) {
                return static_cast<Stage *>(lv_event_dsc_get_user_data(dsc));
            }
        }
    }
    return nullptr;
}

void Stage::on_event(lv_event_t *e)
{
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) {
        return;
    }
    auto *self = static_cast<Stage *>(lv_event_get_user_data(e));
    const Busy busy(*self);
    switch (lv_event_get_code(e)) {
    case LV_EVENT_DELETE:
        self->_root = nullptr;          // Its components go next, and the last of them that is still in use keeps this in memory
        self->_all.clear();
        self->_registry.clear();
        self->_scopes.resize(1);
        self->_scopes[0] = {nullptr, self->_scopes[0].key, {}};
        self->_down = self->_touched = nullptr;
        lv_async_call_cancel(tell, self);
        lv_async_call_cancel(beside, self);
        if (lv_timer_t *timer = std::exchange(self->_let_go, nullptr)) {
            lv_timer_delete(timer);
        }
        self->retire();
        break;
    case LV_EVENT_CLICKED:
        // In LVGL's next round. What lets go may load another screen and delete this one, and LVGL 9.5 uses freed memory if that is done in an event of the old screen
        lv_async_call_cancel(beside, self);
        lv_async_call(beside, self);
        break;
    default:
        break;
    }
}

void Stage::beside(void *self)
{
    static_cast<Stage *>(self)->tapped_beside();
}

uint32_t Stage::scope_of(lv_obj_t *obj) const
{
    for (; obj; obj = lv_obj_get_parent(obj)) {
        for (const Scope &scope : _scopes) {
            if (scope.root == obj) {
                return scope.key;
            }
        }
    }
    return _scopes[0].key;
}

// Its id and those of its parts
static std::vector<std::string> ids_of(const std::string &id, const char *endings)
{
    std::vector<std::string> all = {id};
    for (const char *from = endings; *from;) {
        const char *to = from;
        while (*to && *to != ' ') {
            to++;
        }
        all.push_back(id + std::string(from, to));
        from = *to ? to + 1 : to;
    }
    return all;
}

void Stage::add(Component *one)
{
    if (one->_id.empty()) {
        one->_id = make_id(one->_label);
    }
    if (one->_id.empty()) {
        one->_id = "control";
    }
    const std::string wanted = one->_id;
    std::vector<std::string> others = {"back"};             // Which is what the registry calls the way out
    const Component *in = Component::of(lv_obj_get_parent(one->_obj));      // A part of it has the name that it keeps for that
    for (const Component *other : _all) {
        for (std::string &id : ids_of(other->_id, other == in ? "" : other->id_endings())) {
            others.push_back(std::move(id));
        }
    }
    const auto taken = [&] {
        const std::vector<std::string> own = ids_of(one->_id, one->id_endings());
        return std::find_first_of(own.begin(), own.end(), others.begin(), others.end()) != own.end();
    };
    for (int n = 2; taken(); n++) {
        one->_id = wanted + "-" + std::to_string(n);
    }
    _all.push_back(one);
    one->_context = scope_of(one->_obj);
    _registry.add(one, one->_context);
    note();                     // Nothing lets go while something is being made
}

// LVGL is deleting it, and maybe much more. Nobody is told of anything before that is done
void Stage::remove(Component *one)
{
    if (!_root) {
        return;
    }
    for (size_t i = _scopes.size(); i-- > 1;) {
        if (_scopes[i].root == one->_obj) {     // Deleted without being closed
            _registry.close(_scopes[i].key);
            _scopes.erase(_scopes.begin() + static_cast<std::ptrdiff_t>(i));
            redraw_focus();
        }
    }
    _all.erase(std::remove(_all.begin(), _all.end(), one), _all.end());
    _down = _down == one ? nullptr : _down;
    _touched = _touched == one ? nullptr : _touched;
    _registry.remove(one);
    for (Scope &scope : _scopes) {
        if (scope.focus == one) {
            scope.focus = nullptr;
            scope.held = false;
        }
    }
    // Notices aren't part of a page
    const auto of_page = [&](const Component *other) { return other->_context == _scopes[0].key && other->part() != Part::Toast && other->part() != Part::Hint; };
    if (!_told_page && of_page(one) && std::none_of(_all.begin(), _all.end(), of_page)) {
        renew(_scopes[0].key);
    }
    note();
}

void Stage::tell(void *self)
{
    auto *stage = static_cast<Stage *>(self);
    const Busy busy(*stage);
    stage->_telling = false;
    stage->settle();            // For what was only noted
    if (stage->_root) {
        stage->_registry.tell();
    }
}

void Stage::note()
{
    if (!_root) {
        return;
    }
    _registry.changed();
    if (!_telling) {
        _telling = lv_async_call(tell, this) == LV_RESULT_OK;
    }
}

void Stage::changed()
{
    const Busy busy(*this);
    settle();
    note();
}

void Stage::set_skin(const Skin &skin)
{
    _theme.skin = skin;
    restyle();
}

void Stage::set_theme(const Theme &theme)
{
    _theme = theme;
    restyle();
}

void Stage::restyle()
{
    if (!_root) {
        return;
    }
    lv_obj_set_style_bg_color(_root, lv_color_hex(_theme.colors().background.color), LV_PART_MAIN);
    std::vector<Ref<Component>> all(_all.begin(), _all.end());
    for (const Ref<Component> &one : all) {
        if (one) {
            one->restyled();
            one->resize();
            lv_obj_refresh_ext_draw_size(one->_obj);
        }
    }
    lv_obj_invalidate(_root);
}

// Also those that can't be used now, so that the dial can go on from one
void Stage::collect(lv_obj_t *in, std::vector<Stop> &stops, bool usable) const
{
    const uint32_t count = lv_obj_get_child_count(in);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(in, static_cast<int32_t>(i));
        const bool covered = std::any_of(_scopes.begin(), _scopes.end(), [&](const Scope &scope) { return scope.root == child; });
        if (covered) {
            continue;
        }
        const bool seen = usable && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN);
        Component *one = Component::of(child);
        const bool is_focus = one && one == _scopes.back().focus;
        if (one && ((seen && one->_enabled) || is_focus)) {
            const int own = one->stops();
            for (int stop = 0; stop < own; stop++) {
                stops.push_back({one, stop, seen && one->_enabled && one->can_use(stop)});
            }
            if (is_focus && _scopes.back().stop >= own) {       // It has fewer than it had
                stops.push_back({one, _scopes.back().stop, false});
            }
        }
        collect(child, stops, seen);
    }
}

std::vector<Stage::Stop> Stage::stops_now() const
{
    std::vector<Stop> stops;
    collect(_scopes.back().root, stops);
    return stops;
}

// So many usable ones from there, or as far as they go. -1 if there is none in that direction
int Stage::near(const std::vector<Stop> &stops, int from, int steps)
{
    int found = -1;
    const int by = steps < 0 ? -1 : 1, count = static_cast<int>(stops.size());
    for (int i = from + by; i >= 0 && i < count && steps; i += by) {
        if (stops[static_cast<size_t>(i)].usable) {
            found = i;
            steps -= by;
        }
    }
    return found;
}

// The first one that is still on the screen, however far it was scrolled
int Stage::first_of(const std::vector<Stop> &stops) const
{
    lv_obj_update_layout(_root);
    lv_area_t screen;
    lv_obj_get_coords(_root, &screen);
    int found = -1;
    for (int i = near(stops, -1, 1); i >= 0; i = near(stops, i, 1)) {
        found = i;
        const Stop &one = stops[static_cast<size_t>(i)];
        lv_area_t area;
        lv_obj_get_coords(one.on->obj(), &area);
        if (area.y1 + one.on->stop_box(one.stop).cy() >= screen.y1 + _theme.metrics.control[1] / 2) {
            break;
        }
    }
    return found;
}

bool Stage::usable(const Component &one) const
{
    if (!_root || !one._obj || !one._enabled || !one.offered()) {
        return false;
    }
    if (one.part() != Part::Toast) {
        return on_top(one);
    }
    // A notice belongs to no page and is over what was there when it came
    return _scopes.size() < 2 || lv_obj_get_index(one._obj) > lv_obj_get_index(_scopes.back().root);
}

// What a hand holds and can't be used any more lets go, whether that is a dial or a finger, and what it had opened is shut
void Stage::settle()
{
    const Busy busy(*this);
    if (const Component *one = focused(); held() && (!one->can_be_used() || one->stops() == 0 || !one->holds())) {
        let_go();
    }
    for (size_t i = 0; i + 1 < _scopes.size(); i++) {
        if (Component *under = _scopes[i].focus; std::exchange(_scopes[i].held, false) && under) {
            under->invalidate();
            release(under);
        }
    }
    if (_down && !usable(*_down)) {
        const Late late;
        press_up();
    }
    if (_touched && !usable(*_touched)) {
        const Late late;
        _touched->lose_touch();
    }
    // What a platform's other fingers are on, and what asks. Each may call back and take others away
    std::vector<Ref<Component>> away;
    for (Component *one : _all) {
        if (!usable(*one)) {
            away.push_back(one);
        }
    }
    for (const Ref<Component> &one : away) {
        if (one) {
            const Late late;
            const Busy using_it(*one);
            one->covered();
        }
    }
    close_unused();
}

void Stage::close_unused()
{
    for (size_t i = _scopes.size(); i-- > 1;) {
        if (i < _scopes.size() && _scopes[i].opened && !(_scopes[i].opener && _scopes[i].opener->can_be_used())) {
            const Late late;
            _scopes[i].opened = false;
            if (Component *over = Component::of(_scopes[i].root)) {
                over->shut();           // Which tells whoever wants to know, and may do anything
            }
        }
    }
}

void Stage::opened_by(uint32_t key, Component &opener)
{
    for (size_t i = 1; i < _scopes.size(); i++) {
        if (_scopes[i].key == key) {
            _scopes[i].opened = true;
            _scopes[i].opener = &opener;
        }
    }
}

// Letting go would lead nowhere: a turn would only take it again
bool Stage::nowhere_else() const
{
    const Scope &scope = _scopes.back();
    if (!scope.held || !(scope.always || scope.focus->keeps_dial())) {
        return false;
    }
    const std::vector<Stop> stops = stops_now();
    return std::all_of(stops.begin(), stops.end(), [&](const Stop &one) { return one.on == scope.focus || !one.usable; });
}

bool Stage::has_focus(const Component &one) const
{
    return std::any_of(_scopes.begin(), _scopes.end(), [&](const Scope &scope) { return scope.focus == &one; });
}

void Stage::new_page()
{
    if (!_root) {
        return;
    }
    const Busy busy(*this);
    if (_scopes.size() == 1) {
        let_go();
        if (!_root) {
            return;
        }
    }
    _told_page = true;
    renew(_scopes[0].key);
    note();
}

void Stage::renew(const Component &in)
{
    renew(in._context);
    note();
}

void Stage::rearranged(Component &one, const std::function<int(int)> &now_at)
{
    for (Scope &scope : _scopes) {
        if (scope.focus != &one) {
            continue;
        }
        const int to = now_at(scope.stop);
        scope.stop = to >= 0 ? to : LV_CLAMP(0, scope.stop, LV_MAX(0, one.stops() - 1));
        if (to < 0) {
            renew(one._context);
        }
    }
    one.invalidate();
    if (one._made) {
        note();
    }
}

void Stage::renew(uint32_t key)
{
    _keys++;
    for (Scope &scope : _scopes) {
        scope.key = scope.key == key ? _keys : scope.key;
    }
    for (Component *one : _all) {
        one->_context = one->_context == key ? _keys : one->_context;
    }
    _registry.renew(key, _keys);
}

void Stage::in_order(const std::vector<Component *> &all)
{
    std::map<const Component *, int> places;
    for (size_t i = 0; i < all.size(); i++) {
        places[all[i]] = static_cast<int>(i);
    }
    const auto place = [&](const Component *one) {      // Its own, or that of what it is a part of
        for (lv_obj_t *obj = one->obj(); obj; obj = lv_obj_get_parent(obj)) {
            const Component *here = Component::of(obj);
            const auto found = here ? places.find(here) : places.end();
            if (found != places.end()) {
                return found->second;
            }
        }
        return INT_MAX;
    };
    std::vector<std::pair<int, Component *>> sorted;
    for (Component *one : _all) {
        sorted.emplace_back(place(one), one);
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    std::vector<Source *> order;
    for (size_t i = 0; i < sorted.size(); i++) {
        _all[i] = sorted[i].second;
        order.push_back(sorted[i].second);
    }
    _registry.sort(order);
    note();
}

bool Stage::marks() const
{
    return focused() && _shows_focus && !(unseen() && !focused()->typed_into());
}

bool Stage::without_dial() const
{
    return _theme.metrics.no_dial && !_by_keys;
}

void Stage::by_keys()
{
    const bool keys = std::exchange(_by_keys, true), mouse = std::exchange(_by_mouse, false);
    if (!keys || mouse) {
        redraw_focus();
    }
}

void Stage::redraw_focus()
{
    if (Component *one = focused()) {
        one->invalidate();
    }
}

// It isn't held any more. What comes of that is the app's, and at a moment that nobody chose
void Stage::release(Component *one)
{
    const Late late;
    const Busy using_it(*one);
    one->let_go();
}

void Stage::hold(bool held, bool anew)
{
    const Busy busy(*this);
    Component *one = focused();
    const bool over = this->held() && !held && one;
    _scopes.back().held = held;
    _scopes.back().always = held && one->keeps_dial();
    if (over) {
        release(one);
    }
    if (held && anew) {
        one->taken();
    }
    if (_root) {
        wait();
    }
}

// Starts the 8 seconds from the beginning, for what lets go by itself
void Stage::wait()
{
    const Scope &scope = _scopes.back();
    if (!scope.held || scope.always || !scope.focus->lets_go_by_itself()) {
        if (_let_go) {
            lv_timer_pause(_let_go);
        }
        return;
    }
    if (!_let_go) {
        _let_go = lv_timer_create([](lv_timer_t *timer) {
            auto *self = static_cast<Stage *>(lv_timer_get_user_data(timer));
            const Busy busy(*self);
            lv_timer_pause(timer);
            self->let_go();
        }, LET_GO_MS, this);
    }
    lv_timer_reset(_let_go);
    lv_timer_resume(_let_go);
}

// It, and each that it is in
static std::vector<Component *> with_around(Component *one)
{
    std::vector<Component *> all;
    for (lv_obj_t *obj = one ? one->obj() : nullptr; obj; obj = lv_obj_get_parent(obj)) {
        if (Component *here = Component::of(obj)) {
            all.push_back(here);
        }
    }
    return all;
}

bool Stage::focus(Component *on, int stop, bool held)
{
    if (!on || !on->_obj || !_root || !on_top(*on)) {
        return false;
    }
    const Busy busy(*this), using_it(*on);
    redraw_focus();
    Component *const was = focused();
    const int was_at = focused_stop();
    const Ref<Component> before(was != on ? was : nullptr);
    const std::vector<Component *> had = with_around(was), has = with_around(on);
    std::vector<Ref<Component>> away;                   // It goes from these, and from what is around them
    for (Component *one : had) {
        if (std::find(has.begin(), has.end(), one) == has.end()) {
            away.push_back(one);
        }
    }
    const bool moved = was != on || was_at != stop;
    if (this->held() && moved && was) {
        _scopes.back().held = false;
        release(was);
        // Something may be over it by now, or the app has put the dial elsewhere, which is later than what this is for
        if (!_root || !on->_obj || !on_top(*on) || this->held() || (focused() && focused() != was)) {
            return false;
        }
    }
    Scope &scope = _scopes.back();
    scope.focus = on;
    scope.stop = stop;
    const bool anew = moved || !scope.held;     // The last that is known of it: what follows may call back
    for (Component *one : has) {
        if (std::find(had.begin(), had.end(), one) == had.end()) {
            one->come_to();
        }
    }
    hold(held && on->can_be_used() && on->holds(), anew);
    if (!_root) {
        return false;
    }
    _shows_focus = _shows_focus || held;
    redraw_focus();
    if (moved && on->_obj) {
        on->stop_reached(stop);
    }
    if (before) {
        before->left();
    }
    for (const Ref<Component> &one : away) {
        if (one) {
            one->gone_from();
        }
    }
    return focused() == on && usable(*on);
}

void Stage::let_go()
{
    if (held()) {
        const Busy busy(*this);
        hold(false);
        redraw_focus();
    }
}

static int middle_of(lv_obj_t *obj, const Box &box)
{
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    return area.y1 + box.cy();
}

void Stage::turn(int steps)
{
    const Busy busy(*this);
    settle();
    if (steps == 0 || !_root) {
        return;
    }
    by_keys();
    _scopes.back().unasked = false;
    if (Component *one = _down; one && one->turns_while_down()) {
        const Busy using_it(*one);
        one->turned(steps);
        return;
    }
    press_up();
    _shows_focus = true;
    settle();
    if (!_root) {
        return;
    }
    if (Component *one = focused(); held()) {
        wait();
        const Busy using_it(*one);
        one->turned(steps);
        return;
    }
    const std::vector<Stop> stops = stops_now();
    const int first = near(stops, -1, 1);
    if (first < 0) {
        scroll(steps);
        return;
    }
    if (near(stops, first, 1) < 0 && stops[static_cast<size_t>(first)].on->holds()) {
        Component *only = stops[static_cast<size_t>(first)].on;     // Nothing else the dial could be for
        const Busy using_it(*only);
        if (focus(only, stops[static_cast<size_t>(first)].stop, true)) {
            _scopes.back().always = held();
            wait();
            only->turned(steps);
        }
        return;
    }
    int now = -1;
    for (size_t i = 0; i < stops.size(); i++) {
        if (stops[i].on == focused() && stops[i].stop == focused_stop()) {
            now = static_cast<int>(i);
        }
    }
    int next = now < 0 ? first_of(stops) : near(stops, now, steps);
    if (next < 0) {
        if (stops[static_cast<size_t>(now)].usable) {
            scroll(steps);      // There may be something to read beyond the last control
            redraw_focus();
            return;
        }
        next = near(stops, now, steps < 0 ? 1 : -1);        // What it was on can't be used, and was the last one
    }
    turn_to(stops[static_cast<size_t>(next)].on, stops[static_cast<size_t>(next)].stop);
}

void Stage::turn_to(Component *on, int stop)
{
    const Busy busy(*this);
    const Ref<Component> still(on);
    _shows_focus = _shows_focus || (on && on_top(*on));
    focus(on, stop);
    if (still && _root && focused() == on) {
        reveal(on, stop);
    }
}

void Stage::press_down()
{
    push(true, {lv_tick_get(), false});
}

void Stage::press_down(uint32_t at)
{
    push(true, {at, true});
}

void Stage::press_up()
{
    push(false, {lv_tick_get(), false});
}

void Stage::press_up(uint32_t at)
{
    push(false, {at, true});
}

void Stage::push(bool down, Moment when)
{
    const Busy busy(*this);
    _moment = when;
    if (down) {
        by_keys();
    }
    if (Component *one = std::exchange(_down, nullptr)) {
        const Busy using_it(*one);
        one->pushed(false);
    }
    if (!down || !_root) {
        return;
    }
    settle();
    Component *one = focused();
    if (_root && one && one->held_down() && one->can_be_used() && one->can_use(focused_stop()) && !_scopes.back().unasked) {
        const Busy using_it(*one);
        _shows_focus = true;
        one->invalidate();
        _moment = when;
        _down = one;
        one->pushed(true);
    } else {
        press();
    }
}

bool Stage::keep_down(Component &one, bool down)
{
    const Busy busy(*this), using_it(one);
    if (!down) {
        _down = _down == &one ? nullptr : _down;
        return one.alive();
    }
    const Moment when = _moment;
    press_up();                                 // Which may be for another one, and calls back
    _moment = when;
    if (!usable(one)) {
        return false;
    }
    _down = &one;
    return true;
}

bool Stage::enter()
{
    const Busy busy(*this);
    settle();
    Component *one = _root ? focused() : nullptr;
    if (!one || !usable(*one) || _scopes.back().unasked) {
        return false;
    }
    by_keys();
    const Busy using_it(*one);
    return one->enter_key();
}

void Stage::press()
{
    const Busy busy(*this);
    settle();
    if (!_root) {
        return;
    }
    by_keys();
    Component *one = focused();
    if (!one || !one->_enabled || !one->offered() || focused_stop() >= one->stops() || !one->can_use(focused_stop())) {
        const std::vector<Stop> stops = stops_now();        // Only shows where the dial is
        int at = -1;
        for (size_t i = 0; i < stops.size() && one; i++) {
            at = stops[i].on == one && stops[i].stop == focused_stop() ? static_cast<int>(i) : at;
        }
        int next = at < 0 ? first_of(stops) : near(stops, at, 1);
        next = next < 0 ? near(stops, at, -1) : next;
        _scopes.back().unasked = false;
        if (next >= 0) {
            turn_to(stops[static_cast<size_t>(next)].on, stops[static_cast<size_t>(next)].stop);
        }
        return;
    }
    const Busy using_it(*one);
    _shows_focus = true;
    if (std::exchange(_scopes.back().unasked, false)) {         // The same for what nobody asked for
        redraw_focus();
        return;
    }
    if (held()) {
        wait();
        if (one->next_part()) {
            one->invalidate();
        } else if (_root && focused() == one) {     // And not what that has opened
            let_go();
        }
    } else if (one->holds()) {
        focus(one, focused_stop(), true);
    } else if (one->held_down() && one->turns_while_down()) {
        press_down();           // Both ends of it at once
        press_up();
    } else {
        one->invalidate();
        one->activate(focused_stop());
    }
}

bool Stage::click(Component &one, int stop)
{
    const Busy busy(*this), using_it(one);
    settle();
    if (stop < 0 || stop >= one.stops() || !usable(one) || !one.can_use(stop)) {
        return false;
    }
    by_keys();
    one.clicked(stop);
    return true;
}

bool Stage::back()
{
    if (!_root) {
        return false;
    }
    const Busy busy(*this);
    settle();
    if (!_root) {
        return true;            // It is gone, and so is what there was to leave
    }
    if (held() && !nowhere_else()) {
        const bool unseen = without_dial() && !focused()->typed_into();
        let_go();
        if (!unseen) {
            return true;
        }
        if (!_root) {
            return true;                // Nobody saw that it was held, as nothing is there to turn it. That alone would look as if nothing had happened
        }
    }
    if (_scopes.size() > 1) {
        const auto close = _scopes.back().close;
        close();
        return true;
    }
    return false;
}

void Stage::tapped_beside()
{
    const Busy busy(*this);
    settle();
    if (!_root) {
        return;
    }
    if (held()) {
        if (!nowhere_else()) {
            let_go();
        }
    } else if (_theme.metrics.dial_turns_only && !_theme.metrics.no_dial && _shows_focus && focused()) {
        if (focused()->held_down() && focused()->turns_while_down()) {     // One tap is one end of a press, as such a dial has none
            _down == focused() ? press_up() : press_down();
        } else if (focused()->held_down() && usable(*focused())) {
            click(*focused(), focused_stop());     // It can't hold anything for long
        } else {
            press();
        }
    }
}

bool Stage::scroll(int steps)
{
    const uint32_t count = lv_obj_get_child_count(_scopes.back().root);
    Page *found = nullptr;
    if (Component *one = focused()) {
        found = page_around(one->obj());
    }
    for (uint32_t i = 0; i < count && !found; i++) {
        lv_obj_t *child = lv_obj_get_child(_scopes.back().root, static_cast<int32_t>(i));
        Component *one = Component::of(child);
        found = one && one->part() == Part::Page ? static_cast<Page *>(one) : nullptr;
    }
    return found && found->scroll_by(steps * _theme.px(72));
}

void Stage::reveal(Component *one, int stop)
{
    if (Page *page = page_around(one->obj())) {
        page->scroll_to(*one, stop, _theme.normal() > 0);
    }
}

uint32_t Stage::open_scope(lv_obj_t *root, const std::string &id, const std::string &owner, std::function<void()> close, bool can_leave)
{
    if (!_root) {
        return 0;
    }
    _scopes.push_back({root, ++_keys, std::move(close)});
    _scopes.back().unasked = _nobody_asked;
    _registry.open({id, _keys, owner, can_leave});
    note();
    return _keys;
}

void Stage::close_scope(uint32_t key)
{
    const Busy busy(*this);
    for (size_t i = 1; i < _scopes.size(); i++) {
        if (_scopes[i].key != key) {
            continue;
        }
        const Scope gone = _scopes[i];
        const Ref<Component> held(gone.held ? gone.focus : nullptr);
        _scopes.erase(_scopes.begin() + static_cast<std::ptrdiff_t>(i));
        _registry.close(key);
        // Its object is deleted later, as what closed it may be inside. Its names are free at once: the same dialog has the same ids, wherever it is opened from
        std::vector<Component *> its;
        for (Component *one : _all) {
            if (one->_context == key) {
                its.push_back(one);
            }
        }
        for (Component *one : its) {
            _registry.remove(one);
            _all.erase(std::find(_all.begin(), _all.end(), one));
        }
        if (_let_go) {
            lv_timer_pause(_let_go);
        }
        if (held) {
            release(held.get());
        }
        changed();
        if (_root) {
            redraw_focus();
        }
        return;
    }
}

void Stage::aim()
{
    const std::vector<Stop> stops = stops_now();
    const int first = near(stops, -1, 1);
    if (first >= 0) {
        const Stop one = stops[static_cast<size_t>(first)];
        focus(one.on, one.stop, one.on->keeps_dial());
    }
}

bool Stage::on_top(const Component &one) const
{
    return _root && one._obj && scope_of(one._obj) == _scopes.back().key;
}

// --- Layout -------------------------------------------------------------------------------------------------------

lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

void show_overflow(lv_obj_t *obj)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(obj, [](lv_event_t *e) { lv_event_set_ext_draw_size(e, 32); }, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
    lv_obj_refresh_ext_draw_size(obj);
}

static lv_obj_t *flex(lv_obj_t *parent, lv_flex_flow_t flow, int gap)
{
    lv_obj_t *obj = plain(parent);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    show_overflow(obj);
    lv_obj_set_size(obj, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, flow);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    Stage *stage = Stage::of(parent);
    const int space = gap >= 0 ? gap : stage ? stage->theme().metrics.gap : 0;
    lv_obj_set_style_pad_row(obj, space, LV_PART_MAIN);
    lv_obj_set_style_pad_column(obj, space, LV_PART_MAIN);
    return obj;
}

lv_obj_t *in_a_row(lv_obj_t *parent, int gap)
{
    return flex(parent, LV_FLEX_FLOW_ROW_WRAP, gap);
}

lv_obj_t *in_a_column(lv_obj_t *parent, int gap)
{
    return flex(parent, LV_FLEX_FLOW_COLUMN, gap);
}

Page::Page(lv_obj_t *parent, PageOptions options) : Component(parent, "page", {}), _options(std::move(options))
{
    set_touchable(true);
    lv_obj_add_flag(obj(), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj(), LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_remove_flag(obj(), LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(obj(), LV_DIR_VER);
    lv_obj_set_scrollbar_mode(obj(), LV_SCROLLBAR_MODE_OFF);
    _column = in_a_column(obj());
    // What is in it grew or shrank. The fades at its ends are drawn anew, and it isn't scrolled beyond its end
    lv_obj_add_event_cb(_column, [](lv_event_t *e) {
        auto *self = static_cast<Page *>(lv_event_get_user_data(e));
        if (self->obj()) {
            self->invalidate();
            lv_obj_readjust_scroll(self->obj(), LV_ANIM_OFF);
        }
    }, LV_EVENT_SIZE_CHANGED, this);
    _paints_behind = _options.height > 0;
}

Ref<Page> page(lv_obj_t *parent, PageOptions options)
{
    return make<Page>(parent, std::move(options));
}

Page *page_around(lv_obj_t *obj)
{
    for (; obj; obj = lv_obj_get_parent(obj)) {
        Component *one = Component::of(obj);
        if (one && one->part() == Part::Page) {
            return static_cast<Page *>(one);
        }
    }
    return nullptr;
}

Extent Page::measure(int)
{
    const Metrics &m = theme().metrics;
    return {m.width, _options.height ? _options.height : m.height};
}

// The baseline of the title is where a round screen is wide enough for some words
static int title_middle(const Theme &theme)
{
    return theme.metrics.tiny ? theme.metrics.inset_top + 7 : LV_MAX(theme.px(theme.metrics.round ? 56 : 40), theme.metrics.inset_top + theme.px(26));
}

void Page::restyled()
{
    style();
    _ground = theme().colors().surface.color;
}

void Page::style()
{
    const Metrics &m = theme().metrics;
    lv_obj_set_width(_column, m.column());
    const int gap = _options.gap >= 0 ? _options.gap : m.gap;
    lv_obj_set_style_pad_row(_column, gap, LV_PART_MAIN);
    if (_options.centered) {
        lv_obj_align(_column, LV_ALIGN_CENTER, 0, _options.title.empty() ? (m.inset_top - m.inset_bottom) / 2 : m.tiny ? 6 : theme().px(18));
        return;
    }
    const int top = _options.title.empty() ? LV_MAX(m.round ? theme().px(78) : m.pad, m.inset_top + m.pad) : title_middle(theme()) + (m.tiny ? 8 : theme().px(38));
    lv_obj_align(_column, LV_ALIGN_TOP_MID, 0, top);
    lv_obj_set_style_pad_bottom(obj(), (m.round ? theme().px(130) : m.pad) + m.inset_bottom, LV_PART_MAIN);
}

void Page::set_title(std::string title)
{
    _options.title = std::move(title);
    style();
    invalidate();
}

void Page::paint(Painter &p)
{
    if (_options.height) {
        Look look = card_look(theme(), theme().colors().background.color);
        look.deep = false;
        p.box({0, 0, bounds().w, bounds().h + theme().px(60)}, theme().px(34), look);
        const int y = theme().px(14) - lv_obj_get_scroll_y(obj()), w = theme().px(56);
        p.rect({(bounds().w - w) / 2, y, w, theme().px(5)}, theme().control_radius(theme().px(5)), readable(theme().colors().outline, look.fill, 2));
    }
    if (!_options.title.empty()) {
        const int y = title_middle(theme()) - lv_obj_get_scroll_y(obj());
        const Face &face = theme().metrics.tiny ? theme().fonts.small : theme().fonts.title;
        const int half = face.cap / 2 + 2, width = theme().metrics.free_width(title_middle(theme()) - half, title_middle(theme()) + half) - theme().px(24);
        p.text(face, _options.title, {(bounds().w - width) / 2, y - half, width, 2 * half}, Align::Center, theme().colors().background.on);
    }
}

void Page::paint_after(Painter &p)
{
    // What scrolls off a round screen would be cut at an angle. It fades instead.
    if (!theme().metrics.round || theme().skin.one_bit()) {
        return;
    }
    const int high = theme().px(64);
    const uint32_t color = _options.height ? _ground : theme().colors().background.color;
    if (!_options.height && lv_obj_get_scroll_y(obj()) > 0) {
        p.fade({0, 0, bounds().w, high}, color, Side::Top);
    }
    if (lv_obj_get_scroll_bottom(obj()) > 0) {
        p.fade({0, bounds().h - high, bounds().w, high}, color, Side::Bottom);
    }
}

void Page::scroll_to(const Component &one, int stop, bool animated)
{
    lv_obj_update_layout(obj());
    lv_area_t page;
    lv_obj_get_coords(obj(), &page);
    const int off = middle_of(one.obj(), one.stop_box(stop)) - (page.y1 + page.y2) / 2;
    const int now = lv_obj_get_scroll_y(obj()), end = now + LV_MAX(0, lv_obj_get_scroll_bottom(obj()));
    lv_obj_scroll_to_y(obj(), LV_CLAMP(0, now + off, end), animated ? LV_ANIM_ON : LV_ANIM_OFF);
}

bool Page::scroll_by(int pixels)
{
    lv_obj_update_layout(obj());
    const int now = lv_obj_get_scroll_y(obj()), end = now + LV_MAX(0, lv_obj_get_scroll_bottom(obj()));
    const int to = LV_CLAMP(0, now + pixels, end);
    if (to == now) {
        return false;
    }
    lv_obj_scroll_to_y(obj(), to, theme().normal() ? LV_ANIM_ON : LV_ANIM_OFF);
    return true;
}

void Page::scroll_to_top()
{
    lv_obj_scroll_to_y(obj(), 0, LV_ANIM_OFF);
}

} // namespace arx
