#include "../core.hpp"

#include <algorithm>
#include <cmath>

namespace kit {

static constexpr uint32_t LET_GO_MS = 8000;

// --- Lifetime -----------------------------------------------------------------------------------------------------

Alive::~Alive()
{
    _life->alive = false;
    if (--_life->refs == 0) {
        delete _life;
    }
}

void Alive::retire()
{
    _life->alive = false;
    if (_calls == 0) {
        delete this;
    }
}

Alive::Busy::~Busy()
{
    if (--_one._calls == 0 && !_one._life->alive) {
        delete &_one;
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
    tween->_owner.animated(*tween);
}

void Tween::stop()
{
    lv_anim_delete(this, step);
}

void Tween::jump(float to)
{
    stop();
    _value = _to = to;
    _owner.animated(*this);
}

void Tween::go(float to, uint32_t ms, bool springy)
{
    if (ms == 0 || to == _value) {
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

// --- Component ----------------------------------------------------------------------------------------------------

Component::Component(lv_obj_t *parent, std::string id, std::string label) : _id(std::move(id)), _label(std::move(label))
{
    _stage = Stage::of(parent);
    if (!_stage) {
        __builtin_trap();
    }
    _obj = plain(parent);
    lv_obj_remove_flag(_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(_obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);    // Or LVGL skips DRAW_POST when only the focus mark is redrawn
    lv_obj_add_event_cb(_obj, on_event, LV_EVENT_ALL, this);
}

void Component::begin(int width)
{
    _measuring = false;
    _stage->add(this);
    restyled();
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
        resize();
        changed();
    }
}

void Component::set_enabled(bool enabled)
{
    if (enabled != _enabled) {
        _enabled = enabled;
        invalidate();
        changed();
    }
}

void Component::set_hidden(bool hidden)
{
    if (_obj && lv_obj_has_flag(_obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        lv_obj_set_flag(_obj, LV_OBJ_FLAG_HIDDEN, hidden);
        changed();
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
    return perform(id, operation);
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

void Component::resize()
{
    if (!_obj || !_stage || _measuring) {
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
    lv_obj_set_height(_obj, extent.h);
    if (extent.w > 0 && extent.h > 0 && extent.w < LV_COORD_MAX && extent.h < LV_COORD_MAX) {
        _width = extent.w;
        _height = extent.h;
    }
    _measuring = false;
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
    if (_stage) {
        _stage->changed();
    }
}

Affordance Component::about(Kind kind) const
{
    Affordance one;
    one.id = _id;
    one.label = _label;
    one.kind = kind;
    one.enabled = _enabled;
    return one;
}

int Component::focused_stop() const
{
    return _stage && _stage->focused() == this && _stage->shows_focus() ? _stage->focused_stop() : -1;
}

bool Component::held() const
{
    return _stage && _stage->focused() == this && _stage->held();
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
    int stop = count == 1 ? 0 : -1;
    for (int i = 0; count > 1 && i < count && stop < 0; i++) {
        stop = stop_box(i).contains(x, y) ? i : -1;
    }
    if (stop < 0) {
        return;
    }
    _stage->focus(this, stop, holds());
    if (!holds()) {
        activate(stop);
    }
}

void Component::press_event(lv_event_code_t code)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    lv_point_t at;
    lv_indev_get_point(indev, &at);
    lv_area_t area;
    lv_obj_get_coords(_obj, &area);
    if (code == LV_EVENT_PRESSED) {
        _down = at;
        _pressed = _enabled;
        _dragging = false;
        _pressed_stop = 0;
        for (int i = 0; i < stops() && stops() > 1; i++) {
            if (stop_box(i).contains(at.x - area.x1, at.y - area.y1)) {
                _pressed_stop = i;
            }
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
        if (_enabled && _pressed && (_dragging || LV_MAX(LV_ABS(now.dx), LV_ABS(now.dy)) > 6) && touch(now) && !_dragging && alive()) {
            _dragging = true;       // From now on the page under it stays where it is
            lv_obj_remove_flag(_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: {
        const bool dragged = _dragging;
        _pressed = false;
        if (stops()) {
            invalidate();
        }
        lv_obj_add_flag(_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER));
        now.phase = code == LV_EVENT_RELEASED && dragged ? Touch::Up : Touch::Cancel;
        if (_enabled) {
            touch(now);
        }
        break;
    }
    case LV_EVENT_CLICKED:
        if (!_dragging) {
            const Busy busy(*_stage);
            tapped(now.x, now.y);
        }
        break;
    default:
        break;
    }
}

void Component::handle(lv_event_t *e)
{
    const lv_event_code_t code = lv_event_get_code(e);
    switch (code) {
    case LV_EVENT_DELETE:
        if (_stage) {
            _stage->remove(this);
        }
        _stage = nullptr;
        _obj = nullptr;
        retire();       // Frees it after this call
        break;
    case LV_EVENT_REFR_EXT_DRAW_SIZE:
        if (_stage) {
            lv_event_set_ext_draw_size(e, reach());
        }
        break;
    case LV_EVENT_SIZE_CHANGED:
        if (_stage && !_measuring) {
            const int width = lv_obj_get_width(_obj);
            if (width != _width && width > 0) {
                _measuring = true;
                _width = width;
                const Extent extent = measure(width);
                lv_obj_set_height(_obj, extent.h);
                _measuring = false;
            }
            _height = lv_obj_get_height(_obj);
        }
        break;
    case LV_EVENT_DRAW_MAIN:
    case LV_EVENT_DRAW_POST: {
        if (!_stage) {
            break;
        }
        lv_area_t area;
        lv_obj_get_coords(_obj, &area);
        _width = lv_area_get_width(&area);
        _height = lv_area_get_height(&area);
        Painter p(lv_event_get_layer(e), theme(), area);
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
                p.focus(stop_box(stop), stop_radius(stop), held());
            }
        }
        break;
    }
    case LV_EVENT_PRESSED:
    case LV_EVENT_PRESSING:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_CLICKED:
        if (_stage && _touchable) {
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
    _scopes.push_back({root, 0, {}});
    _registry.on_back([this] { return back(); });
    lv_obj_add_event_cb(root, on_event, LV_EVENT_ALL, this);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(_root, lv_color_hex(_theme.colors().background.color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_root, LV_OPA_COVER, LV_PART_MAIN);
}

Stage::~Stage()
{
    lv_async_call_cancel(tell, this);
    if (_let_go) {
        lv_timer_delete(_let_go);
    }
}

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
        for (Component *one : self->_all) {
            one->_stage = nullptr;      // Their objects go next
        }
        self->_all.clear();
        self->_scopes.resize(1);
        self->_scopes[0].focus = nullptr;
        self->_root = nullptr;
        self->retire();
        break;
    case LV_EVENT_CLICKED:
        self->tapped_beside();
        break;
    default:
        break;
    }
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
    return 0;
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
    const auto taken = [&] { return std::any_of(_all.begin(), _all.end(), [&](const Component *other) { return other->_id == one->_id; }); };
    for (int n = 2; taken(); n++) {
        one->_id = wanted + "-" + std::to_string(n);
    }
    _all.push_back(one);
    _registry.add(one, scope_of(one->_obj));
    changed();
}

void Stage::remove(Component *one)
{
    for (size_t i = _scopes.size(); i-- > 1;) {
        if (_scopes[i].root == one->_obj) {
            close_scope(_scopes[i].key);        // Deleted without being closed
        }
    }
    _all.erase(std::remove(_all.begin(), _all.end(), one), _all.end());
    _registry.remove(one);
    for (Scope &scope : _scopes) {
        if (scope.focus == one) {
            scope.focus = nullptr;
            scope.held = false;
        }
    }
    changed();
}

void Stage::tell(void *self)
{
    auto *stage = static_cast<Stage *>(self);
    const Busy busy(*stage);
    stage->_telling = false;
    stage->_registry.tell();
}

void Stage::changed()
{
    if (!_root) {
        return;
    }
    _registry.changed();
    if (!_telling) {
        _telling = lv_async_call(tell, this) == LV_RESULT_OK;
    }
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
    const std::vector<Component *> all = _all;
    for (Component *one : all) {
        one->restyled();
        one->resize();
        lv_obj_refresh_ext_draw_size(one->_obj);
    }
    lv_obj_invalidate(_root);
}

void Stage::collect(lv_obj_t *in, std::vector<Stop> &stops) const
{
    const uint32_t count = lv_obj_get_child_count(in);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(in, static_cast<int32_t>(i));
        const bool covered = std::any_of(_scopes.begin(), _scopes.end(), [&](const Scope &scope) { return scope.root == child; });
        if (covered || lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) {
            continue;
        }
        Component *one = Component::of(child);
        if (one && one->_enabled) {
            const int own = one->stops();
            for (int stop = 0; stop < own; stop++) {
                stops.push_back({one, stop});
            }
        }
        collect(child, stops);
    }
}

void Stage::redraw_focus()
{
    if (Component *one = focused()) {
        one->invalidate();
    }
}

void Stage::hold(bool held)
{
    _scopes.back().held = held;
    if (!held) {
        if (_let_go) {
            lv_timer_pause(_let_go);
        }
        return;
    }
    if (!_let_go) {
        _let_go = lv_timer_create([](lv_timer_t *timer) {
            auto *self = static_cast<Stage *>(lv_timer_get_user_data(timer));
            lv_timer_pause(timer);
            self->let_go();
        }, LET_GO_MS, this);
    }
    lv_timer_reset(_let_go);
    if (_scopes.back().focus && _scopes.back().focus->keeps_dial()) {
        lv_timer_pause(_let_go);
    } else {
        lv_timer_resume(_let_go);
    }
}

void Stage::focus(Component *on, int stop, bool held)
{
    if (!on || !on->alive() || !_root) {
        return;
    }
    Scope &scope = _scopes.back();
    redraw_focus();
    const bool moved = scope.focus != on || scope.stop != stop;
    scope.focus = on;
    scope.stop = stop;
    hold(held && on->holds());
    if (held) {
        _shows_focus = true;
    }
    redraw_focus();
    if (moved) {
        on->stop_reached(stop);
    }
}

void Stage::let_go()
{
    if (held()) {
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
    if (steps == 0 || !_root) {
        return;
    }
    const Busy busy(*this);
    _shows_focus = true;
    if (held()) {
        if (_let_go) {
            lv_timer_reset(_let_go);
        }
        const Busy using_it(*focused());
        focused()->turned(steps);
        return;
    }
    std::vector<Stop> stops;
    collect(_scopes.back().root, stops);
    if (stops.empty()) {
        scroll(steps);
        return;
    }
    if (stops.size() == 1 && stops[0].on->holds()) {
        focus(stops[0].on, 0, true);        // Nothing else the dial could be for
        lv_timer_pause(_let_go);
        const Busy using_it(*stops[0].on);
        stops[0].on->turned(steps);
        return;
    }
    const int count = static_cast<int>(stops.size());
    int now = -1;
    for (int i = 0; i < count; i++) {
        if (stops[static_cast<size_t>(i)].on == focused() && stops[static_cast<size_t>(i)].stop == focused_stop()) {
            now = i;
        }
    }
    int next;
    if (now < 0) {
        // The first one that is still on the screen, however far it was scrolled
        next = 0;
        lv_obj_update_layout(_root);
        lv_area_t screen;
        lv_obj_get_coords(_root, &screen);
        while (next < count - 1 && middle_of(stops[static_cast<size_t>(next)].on->obj(), stops[static_cast<size_t>(next)].on->stop_box(stops[static_cast<size_t>(next)].stop)) < screen.y1 + _theme.metrics.control[1] / 2) {
            next++;
        }
    } else {
        next = LV_CLAMP(0, now + steps, count - 1);
        if (next == now) {
            scroll(steps);      // There may be something to read beyond the last control
            redraw_focus();
            return;
        }
    }
    turn_to(stops[static_cast<size_t>(next)].on, stops[static_cast<size_t>(next)].stop);
}

void Stage::turn_to(Component *on, int stop)
{
    const Busy busy(*this);
    const Ref<Component> still(on);
    _shows_focus = true;
    focus(on, stop);
    if (still && _root) {
        reveal(on, stop);
    }
}

void Stage::press()
{
    if (!_root) {
        return;
    }
    const Busy busy(*this);
    Component *one = focused();
    if (!one || !one->_enabled) {
        turn(1);        // Shows where the dial is
        return;
    }
    const Busy using_it(*one);
    _shows_focus = true;
    if (held()) {
        lv_timer_reset(_let_go);
        if (!one->next_part()) {
            let_go();
        } else {
            one->invalidate();
        }
    } else if (one->holds()) {
        focus(one, focused_stop(), true);
    } else {
        one->invalidate();
        one->activate(focused_stop());
    }
}

bool Stage::back()
{
    if (!_root) {
        return false;
    }
    const Busy busy(*this);
    if (held() && !lv_timer_get_paused(_let_go)) {
        let_go();
        return true;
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
    if (held()) {
        if (!lv_timer_get_paused(_let_go)) {
            let_go();
        }
    } else if (_shows_focus && focused()) {
        press();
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

uint32_t Stage::open_scope(lv_obj_t *root, const std::string &id, const std::string &owner, std::function<void()> close)
{
    let_go();
    _scopes.push_back({root, ++_keys, std::move(close)});
    _registry.open({id, _keys, owner});
    changed();
    return _keys;
}

void Stage::close_scope(uint32_t key)
{
    for (size_t i = 1; i < _scopes.size(); i++) {
        if (_scopes[i].key == key) {
            hold(false);
            _scopes.erase(_scopes.begin() + static_cast<std::ptrdiff_t>(i));
            _registry.close(key);
            changed();
            redraw_focus();
            return;
        }
    }
}

void Stage::aim()
{
    std::vector<Stop> stops;
    collect(_scopes.back().root, stops);
    if (!stops.empty()) {
        focus(stops[0].on, stops[0].stop, stops[0].on->keeps_dial());
    }
}

bool Stage::on_top(const Component &one) const
{
    return scope_of(one._obj) == _scopes.back().key;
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

} // namespace kit
