#include "../values.hpp"
#include "../motion.hpp"
#include "../series.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// The arcs of dials and gauges leave a gap at the bottom
static constexpr float ARC_START = 225, ARC_SWEEP = 270;

// --- Ranged -------------------------------------------------------------------------------------------------------

Ranged::Ranged(lv_obj_t *parent, std::string id, std::string label, float value, float min, float max, float step, std::string unit,
               std::function<void(float)> on_change, Ways ways)
    : Component(parent, std::move(id), std::move(label)), _on_change(std::move(on_change)), _ways(std::move(ways)), _way(min, max, step, _ways.scale, _ways.steps, _ways.marks),
      _value(within(_way.min(), value, _way.max(), _way.min())), _unit(std::move(unit)), _shown(*this, place())
{
    set_touchable(true);
    _known = _ways.known;
    _turned = lv_tick_get() - 1000;             // The first turn isn't a fast one, also right after the start
    if (_ways.pickup) {
        control_at(_ways.pickup);
    }
}

float Ranged::rest() const
{
    return within(min(), _ways.default_value.value_or(0), max(), min());
}

void Ranged::let_go()
{
    if (_ways.sprung && _known) {
        land(rest(), true);
    }
}

void Ranged::control_at(Maybe at)
{
    if (!at) {
        _pickup.forget();
    } else if (!can_be_used() || !stage()->on_top(*this)) {
        _pickup.lies(_way, *at, known_value());
    } else if (_pickup.moved(_way, *at, known_value(), hold_way())) {
        const Ref<Ranged> self(this);
        land(_pickup.target(_way), false);
        if (!self) {
            return;
        }
    }
    invalidate();
    changed();
}

void Ranged::lost()
{
    _pickup.let_go();
    _pickup.value_is(_way, known_value());
}

// What a finger can't reach a control in the hand can't either
void Ranged::covered()
{
    const bool had = _pickup.has_it();
    lost();
    if (had != _pickup.has_it()) {
        invalidate();
    }
}

void Ranged::set_must_reach(bool must)
{
    if (must != _ways.must_reach) {
        _ways.must_reach = must;
        invalidate();
        changed();
    }
}

void Ranged::set_takes_hold(TakesHold how)
{
    if (how != _ways.takes_hold) {
        _ways.takes_hold = how;
        invalidate();
        changed();
    }
}

void Ranged::forget_value()
{
    if (waits(0, [this] { forget_value(); })) {
        return;
    }
    if (_known) {
        _known = false, _value = min(), _leaving = 0;
        _shown.jump(place());
        invalidate();
        changed();
    }
}

void Ranged::set_value(float value, Maybe control)
{
    if (waits(0, [this, value, control] { set_value(value, control); })) {
        return;
    }
    set_value(value);
    _pickup.forget();
    control_at(control);
}

void Ranged::drag_begins(float share)
{
    _by_cap = _pickup.is_there() && hold_way() == TakesHold::Pickup && _known;
    if (_by_cap) {
        _pickup.forget();
        control_at(_way.under(share));
    }
}

void Ranged::drag(float share)
{
    _by_cap = _by_cap && _pickup.is_there() && _known;
    if (!_by_cap || _pickup.has_it()) {
        finger_has();                           // Only the hollow cap is no value yet
    }
    _by_cap ? control_at(_way.under(share)) : point(share, false);
}

std::string Ranged::reads() const
{
    const int way = control_way();
    if (!_known) {
        return label().empty() ? word("not_known") : word("label_and_value", {{"label", label()}, {"value", word("not_known")}});
    }
    if (!way && !words(_value).empty()) {
        return {};
    }
    const std::string says = joined({heard(_value), way ? word(way > 0 ? "control_up" : "control_down", {{"value", heard(_way.fit(_pickup.at()))}}) : std::string()});
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

float Ranged::shown() const
{
    return _shown.now() == place() ? _value : _way.scaled() ? scales::value_of(_way.scale(), drawn()) : _shown.now();
}

std::string Ranged::words(float value) const
{
    if (_ways.only_says) {
        return _ways.says.own(value, [&](float one) { return within(min(), one, max(), NAN); }).value_or(std::string());
    }
    const std::string says = _ways.says(value);
    return says.empty() ? number_text(value, _way.exact(value), _unit) : says;
}

std::string Ranged::widest() const
{
    std::vector<std::string> all = {words(min()), words(max())};
    if (_ways.only_says) {                      // So that nothing moves while there are no words
        all.push_back(number_text(min(), _way.exact(min()), _unit)), all.push_back(number_text(max(), _way.exact(max()), _unit));
    }
    for (const Said &one : _ways.says.these) {
        all.push_back(one.text);
    }
    if (_ways.says.by) {
        for (int i = 1; i < 10; i++) {
            all.push_back(words(_way.under(static_cast<float>(i) / 10)));
        }
        all.push_back(words(_value));
    } else if (_way.scaled()) {                 // It has more digits in one place than in another
        for (int i = 1; i < 10; i++) {
            all.push_back(words(_way.under(static_cast<float>(i) / 10)));
        }
    }
    return *std::max_element(all.begin(), all.end(), [](const std::string &a, const std::string &b) { return a.size() < b.size(); });
}

void Ranged::set_value(float value)
{
    if ((!std::isfinite(value) && !_known) || waits(0, [this, value] { set_value(value); })) {
        return;
    }
    value = within(min(), value, max(), _value);        // As it is, also between two steps. What isn't a number changes nothing
    if (value != _value || !_known) {
        _value = value, _known = true;
        _leaving = 0;
        _pickup.value_is(_way, _value);
        _shown.go(place(), theme().normal());
        changed();
    }
}

void Ranged::set_at(int at)
{
    if (_way.scaled()) {
        set_value(_way.value(at));
    }
}

void Ranged::reset()
{
    if (_ways.default_value) {
        land(_way.taken(*_ways.default_value, _value), true);
    }
}

void Ranged::set_range(float min, float max, float step)
{
    _way = Travel(min, max, step, _ways.scale, _ways.steps, _ways.marks);
    _value = within(_way.min(), _value, _way.max(), _way.min());
    _leaving = 0;
    _pickup.let_go();                           // It is another way
    _pickup.value_is(_way, known_value());
    _shown.jump(place());
    resize();
    changed();
}

void Ranged::set_marks(std::vector<Mark> marks)
{
    _ways.marks = std::move(marks);
    set_range(min(), max(), _way.step());
}

void Ranged::set_says(Says says, bool only)
{
    _ways.says = std::move(says), _ways.only_says = only;
    resize();
    changed();
}

void Ranged::land(float value, bool glide, int leaving)
{
    _leaving = leaving;
    if (value == _value && _known) {
        return;
    }
    _value = value, _known = true;              // Also if that is what stood for a value that nobody knew
    _pickup.value_is(_way, _value);
    _shown.go(place(), glide ? theme().quick() : 0);
    changed();
    outdated();
    call(_on_change, value);
}

void Ranged::put(float value, bool glide)
{
    land(_way.fit(value), glide);
}

void Ranged::point(float share, bool glide)
{
    land(_way.under(share), glide);
}

void Ranged::nudge(int steps)
{
    if (!_known) {
        return;                                 // Nothing says what one step more would be
    }
    land(_way.moved(_value, steps), true);
}

void Ranged::turned(int steps)
{
    // A long scale takes many turns, so turning fast goes further, on those that always did that
    const uint32_t gap = lv_tick_elaps(_turned);
    const bool up = steps > 0, same = up == _up;
    _turned = lv_tick_get();
    _up = up;
    const int count = _way.count(), faster = !goes_by_time() || _without_time || !same || count <= 40 ? 1 : gap < 30 ? (count > 200 ? 8 : 4) : gap < 70 ? 2 : 1;
    if (_way.marks().empty()) {
        nudge(steps * faster);
        return;
    }
    if (!_known) {
        return;
    }
    int leaving = _leaving;
    const float to = _way.turned(_value, steps, faster, leaving);
    land(to, true, leaving);
}

void Ranged::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Range);
    one.value = _value;
    one.unknown = !_known;
    one.min = min();
    one.max = max();
    one.step = _way.step();
    one.unit = _unit;
    if (const std::string says = _known ? words(_value) : std::string(); _known && (_ways.only_says || !_ways.says(_value).empty())) {
        one.says = says;
    }
    one.marks = _way.marks();
    if (_way.scaled()) {
        one.scale = _way.scale();
        one.steps = _way.steps();
        one.at = at();
    }
    if (_ways.default_value) {
        one.standard = _way.taken(*_ways.default_value, min());
    } else if (_ways.sprung) {
        one.standard = rest();
    }
    one.sprung = _ways.sprung;
    one.passing = _ways.passing || _ways.sprung;        // It is back as soon as nobody holds it
    one.must_reach = _ways.must_reach;
    if (control_way()) {
        one.control = _way.fit(_pickup.at());
    }
    to.push_back(std::move(one));
}

Result Ranged::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Set) {
        if (!operation.option.empty() || operation.value.is_there() == operation.at.has_value() || (operation.at && !_way.scaled())) {
            return Result::BadArguments;        // Words aren't a number. Either a value or a step, and not both
        }
        land(operation.at ? _way.value(*operation.at) : _way.taken(operation.value, _value), true);
        return Result::Done;
    }
    if (operation.op == Op::Nudge) {
        if (!_known || _way.moved(_value, operation.delta) == _value) {
            return Result::NoEffect;
        }
        nudge(operation.delta);
        return Result::Done;
    }
    return Result::Unsupported;
}

// --- Marks --------------------------------------------------------------------------------------------------------

static uint32_t mark_color(const Theme &theme, bool on_it, uint32_t behind)
{
    return theme.skin.one_bit() ? 0xFFFFFF : on_it ? readable(theme.colors().primary.color, behind, 3) : readable(theme.colors().muted, behind, 3);
}

// Below a track, each in the middle under its mark, but for those that would run into the one before
static void words_below(Painter &p, const Travel &way, const Mark *on, const Box &track, int top, int width, uint32_t behind)
{
    const Theme &t = p.theme;
    const Face &small = t.fonts.small;
    int end = -t.px(10);
    for (const Mark &one : way.marks()) {
        const int wide = LV_MIN(text_width(small, one.word) + 1, width), x = track.x + to_whole(way.place(*one.value) * static_cast<float>(track.w));
        const int left = LV_CLAMP(0, x - wide / 2, width - wide);
        if (!one.word.empty() && left >= end + t.px(10)) {
            p.text(small, one.word, {left, top, wide, small.cap}, Align::Center, &one == on ? readable(t.colors().background.on, behind) : readable(t.colors().muted, behind));
            end = left + wide;
        }
    }
}

// --- Slider -------------------------------------------------------------------------------------------------------

static int side_of(const Theme &theme)
{
    return theme.metrics.tiny ? theme.metrics.thumb / 2 : LV_MAX(theme.metrics.thumb, theme.track_width()) / 2;
}

static int head_height(const Theme &theme)
{
    return sizes::HEAD.of(theme);
}

static Box slider_track(const Theme &theme, const Box &bounds, bool bare, int left)
{
    const int side = side_of(theme), high = theme.track_width();
    const int top = bare ? 0 : head_height(theme);
    return {left + side, top + (bounds.h - top - high) / 2, bounds.w - left - 2 * side, high};
}

static Extent slider_extent(const Theme &theme, int width, bool bare)
{
    if (width == NATURAL) {
        width = theme.metrics.column();
    }
    return {width, (bare ? 0 : head_height(theme)) + (theme.metrics.tiny ? theme.metrics.thumb + 2 : LV_MAX(theme.metrics.thumb, theme.track_width()) + theme.px(12))};
}

static void slider_head(Painter &p, const std::string &label, const std::string &value, int width, bool strong, int pad)
{
    const Theme &theme = p.theme;
    const Face &face = theme.metrics.tiny ? theme.fonts.small : theme.fonts.text;
    const Box head = {0, 0, width, head_height(theme)};
    const int words = text_width(face, value);
    p.text(face, value, head.inset(pad, 0), Align::Right, strong ? readable(theme.colors().primary.color, theme.colors().background.color) : theme.colors().background.on);
    p.text(face, label, {pad, 0, width - words - 2 * pad - theme.metrics.gap, head.h}, Align::Left, theme.colors().background.on);
}

Slider::Slider(lv_obj_t *parent, SliderOptions options)
    : Ranged(parent, options.id.empty() ? make_id(options.label) : options.id, options.label, options.value.value_or(options.min), options.min, options.max, options.step,
             options.unit, std::move(options.on_change), {std::move(options.marks), std::move(options.scale), options.steps, options.default_value, std::move(options.says), options.only_says, false, {}, options.passing, TakesHold::Pickup, options.value.has_value(), options.must_reach}),
      _icon(options.icon), _bare(options.label.empty()), _fill(options.fill), _fill_from(options.fill_from)
{
    set_width(options.width);
}

int Slider::below() const
{
    const std::vector<Mark> &marks = way().marks();
    return theme().metrics.tiny || std::all_of(marks.begin(), marks.end(), [](const Mark &one) { return one.word.empty(); }) ? 0 : theme().fonts.small.cap + theme().px(8);
}

Extent Slider::measure(int width)
{
    const Extent all = slider_extent(theme(), width, _bare);
    return {all.w, all.h + below()};
}

int Slider::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

Box Slider::track() const
{
    const Box all = bounds();
    return slider_track(theme(), {all.x, all.y, all.w, all.h - below()}, _bare, _icon ? theme().icon(Size::Medium) + theme().metrics.gap / 2 : 0);
}

void Slider::paint(Painter &p)
{
    if (!_bare) {
        slider_head(p, label(), text(), bounds().w, held(), theme().metrics.tiny ? 0 : side_of(theme()));
    }
    const Box box = track();
    if (_icon) {
        p.icon(*_icon, theme().icon(Size::Medium) / 2, box.cy(), theme().icon(Size::Medium), readable(theme().colors().muted, behind(), 3));
    }
    const float at = drawn();
    const uint32_t color = theme().colors().primary.color;
    const Lit light = known() ? lit(way(), drawn(), _fill, _fill_from) : Lit();
    const Mark *on = known() ? way().mark_at(value()) : nullptr;
    p.track(box, light.from, light.to, color);
    const bool tiny = theme().metrics.tiny;
    const int more = tiny ? 2 : theme().px(9), wide = tiny ? 1 : LV_MAX(1, theme().px(3));
    for (const Mark &one : way().marks()) {             // Beyond the track on both sides
        const int x = box.x + to_whole(fraction(*one.value) * static_cast<float>(box.w)) - wide / 2;
        for (const int y : {box.y - more, box.bottom() + (tiny ? 1 : theme().px(2))}) {
            p.rect({x, y, wide, more - (tiny ? 1 : theme().px(2))}, 0, mark_color(theme(), &one == on, behind()));
        }
    }
    if (below()) {
        words_below(p, way(), on, box, bounds().h - theme().fonts.small.cap - 1, bounds().w, behind());
    }
    if (known()) {                                      // A thumb would say where it is
        p.thumb(box.x + to_whole(LV_CLAMP(0.0f, at, 1.0f) * box.w), box.cy(), theme().metrics.thumb, color);
    } else if (_bare) {                                 // Without a label nothing else says it
        const Face &face = theme().body();
        const int wide = text_width(face, text()) + (theme().metrics.tiny ? 4 : theme().px(20));
        p.rect({box.cx() - wide / 2, box.cy() - face.cap / 2 - 1, wide, face.cap + 2}, 0, behind());
        p.text(face, text(), {box.cx() - wide / 2, box.cy() - face.cap / 2 - 1, wide, face.cap + 2}, Align::Center, readable(theme().colors().muted, behind()));
    }
}

bool Slider::touch(const Touch &touch)
{
    if (touch.phase == Touch::Drag && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        if (!take_dial(0, true)) {
            return true;
        }
        const Box box = track();
        finger_has();
        point(static_cast<float>(touch.x - box.x) / static_cast<float>(LV_MAX(1, box.w)), false);
        return true;
    }
    return false;
}

void Slider::tapped(int x, int y)
{
    const Box box = track();
    Ranged::tapped(x, y);
    if (has_dial() && y >= box.y - theme().metrics.thumb && x >= box.x - side_of(theme())) {
        point(static_cast<float>(x - box.x) / static_cast<float>(LV_MAX(1, box.w)), true);
    }
}

Ref<Slider> slider(lv_obj_t *parent, SliderOptions options)
{
    return make_with<Slider>(parent, std::move(options));
}

// --- Fader --------------------------------------------------------------------------------------------------------

Fader::Fader(lv_obj_t *parent, FaderOptions options)
    : Ranged(parent, options.id, options.label, options.value.value_or(options.min), options.min, options.max, options.step, options.unit, options.on_change, {options.marks, options.scale, options.steps, options.default_value, options.says, options.only_says, options.sprung, options.pickup, options.passing, options.takes_hold, options.value.has_value(), options.must_reach}), _options(std::move(options))
{
    set_width(_options.width);
}

int Fader::length() const
{
    return _options.length > 0 ? _options.length : sizes::FADER.of(theme());
}

// On a tiny screen its value and its label are beside it
int Fader::above() const
{
    return theme().metrics.tiny || !_options.shows_value ? 0 : theme().fonts.text.cap + theme().px(14);
}

std::vector<Fader::Line> Fader::lines() const
{
    const Theme &t = theme();
    std::vector<Line> all;
    if (t.metrics.tiny) {
        for (const Mark &one : way().marks()) {
            all.push_back({*one.value, {}, true});
        }
        return all;
    }
    const float apart = static_cast<float>(t.fonts.small.cap + t.px(8)) / static_cast<float>(LV_MAX(1, length()));
    const auto free = [&](float value) { return std::none_of(all.begin(), all.end(), [&](const Line &one) { return !one.text.empty() && fabsf(fraction(one.value) - fraction(value)) < apart; }); };
    const auto number = [&](float value) { return _options.says ? words(value) : number_text(value, way().step()); };
    for (const Mark &one : way().marks()) {             // They come first
        const std::string text = !one.word.empty() ? one.word : _options.ruler ? number(*one.value) : std::string();
        all.push_back({*one.value, free(*one.value) ? text : std::string(), true});
    }
    if (_options.ruler) {
        for (const float value : ruled(way(), LV_MAX(2, static_cast<int>(static_cast<float>(length()) / static_cast<float>(2 * t.fonts.small.cap + t.px(8)))))) {
            if (free(value)) {
                all.push_back({value, number(value), false});
            }
        }
    }
    return all;
}

const Fader::Sides &Fader::sides() const
{
    if (!_sides || (widest_goes_by_value() && _sides->value != value())) {
        const bool writes = theme().metrics.tiny || _options.shows_value;
        const std::string wide = writes ? widest() : std::string();
        Sides now;
        now.lines = lines(), now.value = value();
        now.left = left_side(wide), now.right = right_side(now.left, wide, now.lines);
        _sides = std::move(now);
    }
    return *_sides;
}

int Fader::left_side(const std::string &widest) const
{
    const Theme &t = theme();
    int wide = sizes::CAP_WIDTH.of(t);
    if (!t.metrics.tiny) {
        wide = LV_MAX(wide, LV_MAX(_options.shows_value ? text_width(t.fonts.text, widest) + 1 : 0, text_width(t.fonts.small, t.skin.capitals ? capitals(shown_name()) : shown_name()) + 1));
    }
    return (wide + 1) / 2;
}

int Fader::right_side(int left, const std::string &widest, const std::vector<Line> &lines) const
{
    const Theme &t = theme();
    const int cap = sizes::CAP_WIDTH.of(t) / 2;
    if (t.metrics.tiny) {
        return !_options.shows_value && !_options.shows_label ? cap : cap + LV_MAX(text_width(t.fonts.small, shown_name()), text_width(t.fonts.small, widest)) + 6;
    }
    int wide = left;
    for (const Line &one : lines) {
        wide = LV_MAX(wide, one.text.empty() ? 0 : cap + t.px(24) + text_width(t.fonts.small, one.text) + 1);
    }
    return wide;
}

Extent Fader::measure(int width)
{
    const Theme &t = theme();
    _sides.reset();
    const int own = sides().left + sides().right;
    return {width == NATURAL ? LV_MIN(own, t.metrics.column()) : width, above() + length() + sizes::CAP_HEIGHT.of(t) + (t.metrics.tiny || shown_name().empty() ? 2 : t.px(14) + t.fonts.small.cap + 2)};
}

Box Fader::track() const
{
    const Theme &t = theme();
    const int wide = t.metrics.tiny ? 3 : LV_MAX(3, t.track_width()), middle = LV_MAX(0, (bounds().w - sides().left - sides().right) / 2) + sides().left;
    return {middle - wide / 2, above() + sizes::CAP_HEIGHT.of(t) / 2, wide, length()};
}

Box Fader::stop_box(int) const
{
    const Theme &t = theme();
    const Box box = track();
    const int wide = sizes::CAP_WIDTH.of(t), high = sizes::CAP_HEIGHT.of(t);
    return {box.cx() - wide / 2, box.y - high / 2, wide, box.h + high};
}

void Fader::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const Face &small = t.fonts.small;
    const Box box = track();
    const uint32_t color = t.tone(_options.tone).color, ink = readable(colors.background.on, behind()), muted = readable(colors.muted, behind());
    const int cap = sizes::CAP_WIDTH.of(t), high = sizes::CAP_HEIGHT.of(t);
    const std::string name = t.skin.capitals ? capitals(shown_name()) : shown_name();
    if (tiny) {
        const int from = box.cx() + cap / 2 + 4, room = bounds().w - from;
        p.text(small, name, {from, 1, room, small.cap}, Align::Left, muted);
        p.text(small, _options.shows_value || _options.shows_label ? text() : std::string(), {from, shown_name().empty() ? 1 : small.cap + 4, room, small.cap}, Align::Left, ink);
    } else {
        const int half = LV_MIN(box.cx(), bounds().w - box.cx());
        if (_options.shows_value) {
            p.text(t.fonts.text, text(), {box.cx() - half, 0, 2 * half, t.fonts.text.cap + 1}, Align::Center, held() ? readable(colors.primary.color, behind()) : ink);
        }
        p.text(small, name, {box.cx() - half, bounds().h - small.cap - 1, 2 * half, small.cap}, Align::Center, muted);
    }
    const Lit light = known() ? lit(way(), drawn(), _options.fill, _options.fill_from) : Lit();
    p.track(box, light.from, light.to, color);
    const auto y = [&](float share) { return box.bottom() - to_whole(share * static_cast<float>(box.h)); };
    const Mark *on = known() ? way().mark_at(value()) : nullptr;
    for (const Line &one : sides().lines) {
        const bool here = on && one.mark && one.value == *on->value;
        const int thick = tiny ? 1 : LV_MAX(1, t.px(one.mark ? 4 : 2)), out = tiny ? 2 : t.px(one.mark ? 14 : 8), gap = box.w / 2 + (tiny ? 2 : t.px(6)), at = y(fraction(one.value));
        const uint32_t line = mark_color(t, here, behind());
        for (const int side : {-1, 1}) {                // A mark is on both sides of the way
            if (one.mark || side > 0) {
                p.rect({side < 0 ? box.cx() - gap - out : box.cx() + gap, at - thick / 2, out, thick}, 0, line);
            }
        }
        p.text(small, one.text, {box.cx() + cap / 2 + t.px(24), at - small.cap / 2, bounds().w - box.cx() - cap / 2 - t.px(24), small.cap}, Align::Left, here ? ink : muted);
    }
    paint_pickup(p, box, cap, high);
    if (!known()) {
        return;                                         // A cap would say where it is
    }
    const CapLook look = cap_look(t, color, behind());
    const Box handle = {box.cx() - cap / 2, y(drawn()) - high / 2, cap, high};
    const int radius = tiny ? 1 : LV_MIN(t.control_radius(high), t.px(8)), edge = tiny ? 1 : LV_MAX(1, t.px(look.wide ? 5 : 2));
    if (const ThumbShade shade = thumb_shade(t.skin); shade.percent) {
        p.rect({handle.x, handle.y + t.px(static_cast<float>(shade.down)), handle.w, handle.h}, radius, shade.color, shade.percent);
    }
    p.rect(handle, radius, look.edge);
    p.rect(handle.inset(edge), LV_MAX(0, radius - edge), look.fill);
    const int thick = tiny ? 1 : LV_MAX(2, t.px(4));
    p.rect({handle.x + edge + (tiny ? 1 : t.px(4)), handle.cy() - thick / 2, handle.w - 2 * (edge + (tiny ? 1 : t.px(4))), thick}, 0, look.line);
}

// The control in the hand, where it stands, and which way it has to go: hollow, so that nobody takes it for the value
void Fader::paint_pickup(Painter &p, const Box &box, int cap, int high) const
{
    const Theme &t = theme();
    const int up = control_way();
    if (!up) {
        return;
    }
    const bool tiny = t.metrics.tiny;
    const int y = box.bottom() - to_whole(fraction(pickup().at()) * static_cast<float>(box.h));
    const uint32_t ink = t.skin.one_bit() ? 0xFFFFFF : readable(t.colors().muted, behind(), 3);
    const Box ghost = {box.cx() - cap / 2, y - high / 2, cap, high};
    p.rect(ghost.inset(tiny ? 1 : t.px(3)), 0, behind());
    p.frame(ghost, tiny ? 1 : LV_MIN(t.control_radius(high), t.px(8)), ink, tiny ? 1 : LV_MAX(1, t.px(3)));
    p.icon(up > 0 ? icons::chevron_up : icons::chevron_down, box.cx(), y, tiny ? 7 : high - t.px(4), ink, 1.3f);
}

bool Fader::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag) {
        const bool was = std::exchange(_dragged, false);
        const Ref<Fader> self(this);
        if (was && touch.phase != Touch::Down && dragged_control() && control_way()) {
            call(_options.on_control, way().fit(pickup().at()));
        }
        if (self && sprung() && touch.phase != Touch::Down && held()) {
            stage()->let_go();
        }
        return false;
    }
    const Box box = track();
    const int beside = LV_MAX(sizes::CAP_WIDTH.of(theme()), theme().px(60)) / 2;
    if (touch.phase == Touch::Drag && LV_ABS(touch.dy) >= LV_ABS(touch.dx) && (taken_before() || LV_ABS(touch.x - touch.dx - box.cx()) <= beside)) {
        if (take_dial(0, true)) {
            const auto at = [&](int y) { return static_cast<float>(box.bottom() - y) / static_cast<float>(LV_MAX(1, box.h)); };
            const Ref<Fader> self(this);
            if (!std::exchange(_dragged, true)) {
                drag_begins(at(touch.y - touch.dy));
            }
            if (self && has_dial()) {
                drag(at(touch.y));
            }
        }
        return true;
    }
    return false;
}

void Fader::tapped(int x, int y)
{
    const Box box = stop_box(0);
    Ranged::tapped(x, y);
    if (has_dial() && !sprung() && box.contains(x, y)) {     // A tap holds nothing for long enough to move a spring
        point(static_cast<float>(track().bottom() - y) / static_cast<float>(LV_MAX(1, track().h)), true);
    }
}

Ref<Fader> fader(lv_obj_t *parent, FaderOptions options)
{
    return make_with<Fader>(parent, std::move(options));
}

// --- RangeSlider --------------------------------------------------------------------------------------------------

RangeSlider::RangeSlider(lv_obj_t *parent, RangeSliderOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    _way = Travel(_options.min, _options.max, _options.step);
    _options.min = _way.min(), _options.max = _way.max(), _options.step = _way.step();
    _options.low = within(_options.min, _options.low, _options.max, _options.min);
    _options.high = within(_options.low, _options.high, _options.max, _options.max);
    set_width(_options.width);
    set_touchable(true);
}

Extent RangeSlider::measure(int width)
{
    return slider_extent(theme(), width, _options.label.empty());
}

int RangeSlider::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

Box RangeSlider::track() const
{
    return slider_track(theme(), bounds(), _options.label.empty(), 0);
}

void RangeSlider::set(float low, float high)
{
    // What a finger has goes by the finger, and the other one is held on its side of that
    if (waits(0, [this, low] { set(low, _options.high); })) {
        _options.high = within(_options.low, high, _options.max, _options.high);
    } else if (waits(1, [this, high] { set(_options.low, high); })) {
        _options.low = within(_options.min, low, _options.high, _options.low);
    } else {
        _options.low = within(_options.min, low, _options.max, _options.low);
        _options.high = within(_options.low, high, _options.max, LV_MAX(_options.low, _options.high));
    }
    invalidate();
    changed();
}

bool RangeSlider::put(bool second, float value)
{
    float &mine = second ? _options.high : _options.low;
    value = within(_options.min, value, _options.max, mine);
    value = second ? LV_CLAMP(_options.low, value, _options.max) : LV_CLAMP(_options.min, value, _options.high);
    if (value == mine) {
        return false;
    }
    mine = value;
    invalidate();
    changed();
    outdated(second);
    call(_options.on_change, _options.low, _options.high);
    return true;
}

void RangeSlider::turned(int steps)
{
    put(_second, _way.moved(_second ? _options.high : _options.low, steps));
}

bool RangeSlider::next_part()
{
    if (!_second && can(true)) {
        _second = true;     // The second press is for the second number, the third lets go
        return true;
    }
    return false;
}

void RangeSlider::parts_changed()
{
    if (held() && !can(_second)) {
        stage()->let_go();
    }
}

std::optional<std::string> RangeSlider::own_words(bool second) const
{
    return (second ? _options.high_says : _options.low_says).own(second ? _options.high : _options.low, [&](float one) { return within(_options.min, one, _options.max, NAN); });
}

void RangeSlider::set_low_says(Says says)
{
    _options.low_says = std::move(says);
    invalidate();
    changed();
}

void RangeSlider::set_high_says(Says says)
{
    _options.high_says = std::move(says);
    invalidate();
    changed();
}

// "80 Hz - 3.6 kHz". Without words for one of the two it says which the other is: "to 3.6 kHz"
std::string RangeSlider::words() const
{
    const std::string low = own_words(false).value_or(number_text(_options.low, _options.step, _options.low_says.given() || _options.high_says.given() ? _options.unit : "")), high = own_words(true).value_or(number_text(_options.high, _options.step, _options.unit));
    if (!low.empty() && !high.empty()) {
        return word("low_to_high", {{"low", low}, {"high", high}});
    }
    return low.empty() && high.empty() ? std::string() : word(low.empty() ? "only_to" : "only_from", {{"value", low.empty() ? high : low}});
}

bool RangeSlider::touch(const Touch &touch)
{
    const Box box = track();
    const float span = _options.max - _options.min;
    const float there = _options.min + span * static_cast<float>(touch.x - box.x) / LV_MAX(1, box.w);
    if (touch.phase == Touch::Drag && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        if (!held()) {
            if (!take_dial(0, true)) {
                return true;
            }
            const float from = there - span * static_cast<float>(touch.dx) / LV_MAX(1, box.w);
            _second = !can(false) || (can(true) && (fabsf(from - _options.high) < fabsf(from - _options.low) || (from > _options.high)));
        }
        finger_has(_second);
        put(_second, _way.fit(there));
        return true;
    }
    if (touch.phase == Touch::Down && held()) {
        _second = !can(false) || (can(true) && fabsf(there - _options.high) < fabsf(there - _options.low));
        invalidate();
    }
    return false;
}

std::optional<Component::PartMark> RangeSlider::part_mark(const std::string &part) const
{
    if (part != "low" && part != "high") {
        return {};
    }
    const Box box = track();
    const float span = LV_MAX(_options.max - _options.min, 0.0001f), at = part == "high" ? _options.high : _options.low;
    const int size = theme().metrics.thumb;
    return PartMark{{box.x + to_whole((at - _options.min) / span * static_cast<float>(box.w)) - size / 2, box.cy() - size / 2, size, size}, LV_RADIUS_CIRCLE};
}

void RangeSlider::paint(Painter &p)
{
    if (!_options.label.empty()) {
        slider_head(p, label(), words(), bounds().w, held(), theme().metrics.tiny ? 0 : side_of(theme()));
    }
    const Box box = track();
    const float span = LV_MAX(_options.max - _options.min, 0.0001f);
    const float low = (_options.low - _options.min) / span, high = (_options.high - _options.min) / span;
    const uint32_t color = theme().colors().primary.color;
    p.track(box, low, high, color);
    for (const bool second : {false, true}) {
        const int x = box.x + to_whole((second ? high : low) * box.w);
        const int size = theme().metrics.thumb;
        if (held() && second == _second) {
            p.circle(x, box.cy(), LV_MIN(size / 2 + theme().px(5), LV_MAX(size / 2, room_beside(x))), theme().px(3), theme().colors().focus);     // Which of the two the dial moves
        }
        paint_part(p, can(second), {x - size / 2, box.cy() - size / 2, size, size}, [&] { p.thumb(x, box.cy(), size, color); });
    }
}

void RangeSlider::describe(std::vector<Affordance> &to) const
{
    for (const bool second : {false, true}) {
        Affordance one = about(Kind::Range);
        one.id += second ? "-high" : "-low";
        const std::string own = heard_name(second ? "high" : "low", {}), all = one.label.empty() ? word("value") : one.label;
        one.label = own.empty() ? word(second ? "to" : "from", {{"label", all}}) : word("label_and_part", {{"label", all}, {"part", own}});
        one.value = second ? _options.high : _options.low;
        one.min = second ? _options.low : _options.min;
        one.max = second ? _options.max : _options.high;
        one.step = _options.step;
        one.unit = _options.unit;
        one.says = own_words(second);
        say_off(one, second ? "high" : "low");
        to.push_back(std::move(one));
    }
}

Result RangeSlider::perform(const std::string &which, const Operation &operation)
{
    const bool second = which == id() + "-high";
    if (operation.op == Op::Nudge) {
        return put(second, _way.moved(second ? _options.high : _options.low, operation.delta)) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    put(second, _way.fit(operation.value));
    return Result::Done;
}

Ref<RangeSlider> range_slider(lv_obj_t *parent, RangeSliderOptions options)
{
    return make_with<RangeSlider>(parent, std::move(options));
}

// --- Dial ---------------------------------------------------------------------------------------------------------

Dial::Dial(lv_obj_t *parent, DialOptions options)
    : Ranged(parent, options.id, options.label, options.value.value_or(options.min), options.min, options.max, options.step, options.unit, options.on_change,
             {options.marks, options.scale, options.steps, options.default_value, options.says, options.only_says, options.sprung, options.pickup, options.passing, options.takes_hold, options.value.has_value(), options.must_reach}),
      _options(std::move(options)), _drawn(drawn())
{
    let_through(_options.lets_through);
}

static int arc_width(const Theme &theme, int size)
{
    if (theme.metrics.tiny) {
        return 5;
    }
    const int width = theme.track_width() * 3 / 2;
    return LV_MIN(size / 8, theme.skin.track == Track::Thin ? theme.px(6) : width);
}

Extent Dial::measure(int)
{
    const Metrics &m = theme().metrics;
    const int size = _options.size ? _options.size : LV_MIN(m.width, m.height) - (m.tiny ? 4 : 2 * theme().px(38));
    return {size, size};
}

void Dial::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool endless = _options.endless;
    const int size = bounds().w, thumb = t.metrics.thumb, width = endless ? LV_MIN(arc_width(t, size), LV_MAX(3, t.px(12))) : arc_width(t, size);
    const int spare = t.metrics.tiny || endless ? 0 : LV_MAX(0, (thumb - width) / 2);
    const int cx = size / 2, cy = size / 2, radius = size / 2 - spare - 1;
    const uint32_t color = t.tone(_options.tone).color;
    const float at = drawn();
    const Lit light = known() ? lit(way(), drawn(), _options.fill, _options.fill_from) : Lit();
    p.arc_track(cx, cy, radius, width, ARC_START, ARC_SWEEP, light.from, light.to, color);
    const bool large = size >= t.px(230);
    if (!way().marks().empty()) {
        paint_marks(p, cx, cy, static_cast<float>(radius - width), large && !t.metrics.tiny);
    }
    if (const int up = control_way()) {      // The control in the hand: a hollow dot on the way, and an arrow after it to where it has to go
        const bool tiny = t.metrics.tiny;
        const float there = ARC_START + ARC_SWEEP * fraction(pickup().at()), middle = static_cast<float>(radius) - static_cast<float>(width) / 2;
        const int dot = tiny ? 2 : LV_MAX(t.px(9), width / 2 + t.px(4)), line = tiny ? 1 : LV_MAX(1, t.px(3));
        const uint32_t ink = t.skin.one_bit() ? 0xFFFFFF : readable(colors.muted, behind(), 3);
        p.disc(circle_x(cx, middle, there), circle_y(cy, middle, there), dot, behind());
        p.circle(circle_x(cx, middle, there), circle_y(cy, middle, there), dot, line, ink);
        const float turn = 57.29578f / LV_MAX(1.0f, middle) * static_cast<float>(up), tip = there + turn * static_cast<float>(dot) * 2.8f, back = there + turn * static_cast<float>(dot) * 1.9f;
        for (const int side : {-1, 1}) {
            const float beside = middle + static_cast<float>(side * dot) * 0.8f;
            p.line(circle_x(cx, middle, tip), circle_y(cy, middle, tip), circle_x(cx, beside, back), circle_y(cy, beside, back), line, ink);
        }
    }
    if (endless) {
        paint_knob(p, cx, cy, knob(radius - width));
    } else if (!t.metrics.tiny && known()) {
        const float angle = ARC_START + ARC_SWEEP * LV_CLAMP(0.0f, at, 1.0f), middle = static_cast<float>(radius) - static_cast<float>(width) / 2;
        const int x = circle_x(cx, middle, angle), y = circle_y(cy, middle, angle);
        if (t.skin.thumb == Thumb::Bar || t.skin.thumb == Thumb::Square) {     // A bar across the arc, whatever the angle
            const float half = static_cast<float>(width) / 2 + static_cast<float>(t.px(7));
            const uint32_t ink = t.skin.surface == Surface::Glow ? colors.focus : colors.background.on;
            p.line(circle_x(cx, middle - half, angle), circle_y(cy, middle - half, angle), circle_x(cx, middle + half, angle),
                   circle_y(cy, middle + half, angle), t.px(t.skin.one_bit() ? 18 : 10), ink, false);
        } else {
            p.thumb(x, y, thumb, color);
        }
    }
    // The number, with its label below and its icon above
    const int inner = endless ? 2 * (knob(radius - width) - (t.metrics.tiny ? 4 : t.px(14))) : 2 * (radius - width) * 8 / 10;
    const Face *chosen = t.metrics.tiny ? &t.fonts.title : large ? &t.fonts.display : &t.fonts.title;
    if (!t.metrics.tiny && (endless || _options.says)) {     // Words, and a knob, leave less room than a number has
        for (const Face *smaller : {&t.fonts.title, &t.fonts.text, &t.fonts.small}) {
            chosen = text_width(*chosen, text()) > inner ? smaller : chosen;
        }
    }
    const Face &face = *chosen;
    const uint32_t under = endless ? knob_look(t, behind()).fill : behind();
    if (endless && shown_name().empty() && !t.metrics.tiny && text_width(face, text()) > inner) {        // No room on such a small knob, but some between the ends of its ring
        p.text(t.fonts.small, text(), {0, cy + radius - t.fonts.small.cap - 1, size, t.fonts.small.cap + 2}, Align::Center, readable(colors.muted, behind()));
    } else if (!endless || t.metrics.tiny || text_width(t.fonts.small, text()) <= inner) {       // Three dots would say nothing
        p.text(face, text(), {cx - inner / 2, cy - face.cap, inner, 2 * face.cap}, Align::Center, endless ? readable(colors.background.on, under) : colors.background.on);
    }
    if (!shown_name().empty()) {
        const Face &small = large ? t.fonts.text : t.fonts.small;
        const std::string name = t.skin.capitals ? capitals(shown_name()) : shown_name();
        const int gap = radius * (t.metrics.tiny ? 15 : 13) / 10;               // Between the ends of the ring, where that of a knob has its place
        const Box place = endless ? Box{cx - gap / 2, cy + radius - small.cap - 1, gap, small.cap + 2} : Box{cx - inner / 2, cy + face.cap / 2 + (t.metrics.tiny ? 3 : t.px(18)), inner, small.cap + 2};
        p.text(small, name, place, Align::Center, readable(colors.muted, behind()));
    }
    if (_options.icon && large && (!endless || knob(radius - width) > face.cap / 2 + t.px(50) + t.icon(Size::Large) / 2)) {
        p.icon(*_options.icon, cx, cy - face.cap / 2 - t.px(44), t.icon(Size::Large), readable(color, under, 3));
    }
}

void Dial::animated(const Tween &)
{
    // Only the part of the arc that changed and the number are drawn again: a third of the pixels
    const float from = _drawn, to = drawn();
    _drawn = to;
    const int size = bounds().w;
    if (size <= 0 || theme().skin.states.focus == FocusMark::Glow || _options.endless || !way().marks().empty() || pickup().is_there()) {
        invalidate();
        return;
    }
    const int inner = size * 6 / 10;
    invalidate(Box{(size - inner) / 2, size * 3 / 10, inner, size * 45 / 100});
    const int reach = theme().metrics.thumb;
    invalidate(arc_box(size / 2, size / 2, (size - reach) / 2, ARC_START + ARC_SWEEP * from, ARC_START + ARC_SWEEP * to, reach));
}

float Dial::at(int x, int y) const
{
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    const float away = sqrtf(dx * dx + dy * dy);
    if (away < middle * 0.68f || away > middle * 1.12f) {
        return NAN;
    }
    float angle = atan2f(dx, -dy) * 180 / 3.14159265f - ARC_START;     // From the start of the arc
    while (angle < -45) {
        angle += 360;
    }
    return LV_CLAMP(0.0f, angle / ARC_SWEEP, 1.0f);
}

// Its ring to its edge, all the way around: the gap below belongs to it, as a finger that goes along it does. An endless one is a knob, and so all of its circle.
// at() goes a little further, for a finger that misses the ring where nothing else could be meant. Here something else is
bool Dial::is_drawn(int x, int y) const
{
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    return dx * dx + dy * dy <= middle * middle && (_options.endless || !std::isnan(at(x, y)));
}

// Half of how wide the knob in the ring is. The marks and their words are around it
int Dial::knob(int inner) const
{
    const Theme &t = theme();
    if (t.metrics.tiny) {
        return inner - 2 - (way().marks().empty() ? 0 : 3);
    }
    int room = way().marks().empty() ? 0 : t.px(12);
    if (bounds().w >= t.px(230)) {
        for (const Mark &one : way().marks()) {
            const float angle = (ARC_START + ARC_SWEEP * fraction(*one.value)) / 57.29578f;
            const int across = static_cast<int>(fabsf(sinf(angle)) * static_cast<float>(text_width(t.fonts.small, one.word)) + fabsf(cosf(angle)) * static_cast<float>(t.fonts.small.cap));
            room = LV_MAX(room, one.word.empty() ? 0 : t.px(22) + LV_MIN(across, inner / 3));
        }
    }
    const int knob = inner - t.px(8) - room;           // Its label is below it, where the ring is open
    return shown_name().empty() ? knob : LV_MIN(knob, bounds().w / 2 - t.fonts.small.cap - t.px(7));
}

void Dial::paint_marks(Painter &p, int cx, int cy, float outer, bool with_words) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Face &small = t.fonts.small;
    const Mark *on = known() ? way().mark_at(value()) : nullptr;
    const float out = outer - static_cast<float>(tiny ? 1 : t.px(5)), in = out - static_cast<float>(tiny ? 2 : t.px(10));
    for (const Mark &one : way().marks()) {
        const float angle = ARC_START + ARC_SWEEP * fraction(*one.value), turned = angle / 57.29578f;
        p.line(circle_x(cx, out, angle), circle_y(cy, out, angle), circle_x(cx, in, angle), circle_y(cy, in, angle), tiny ? 1 : t.px(4), mark_color(t, &one == on, behind()), false);
        if (with_words && !one.word.empty()) {
            const int wide = LV_MIN(text_width(small, one.word) + 1, static_cast<int>(outer * 0.6f));
            const float away = in - static_cast<float>(t.px(6)) - (fabsf(sinf(turned)) * static_cast<float>(wide) + fabsf(cosf(turned)) * static_cast<float>(small.cap)) / 2;
            p.text(small, one.word, {circle_x(cx, away, angle) - wide / 2, circle_y(cy, away, angle) - small.cap / 2, wide, small.cap}, Align::Center, &one == on ? readable(t.colors().background.on, behind()) : readable(t.colors().muted, behind()));
        }
    }
}

// It has a notch, as only that shows that it was turned
void Dial::paint_knob(Painter &p, int cx, int cy, int radius) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Look look = knob_look(t, behind());
    p.disc(cx, cy, radius, look.line);
    p.disc(cx, cy, radius - (tiny ? 1 : LV_MAX(1, t.px(2))), look.fill);
    const float out = static_cast<float>(radius) - static_cast<float>(tiny ? 2 : t.px(4)), in = out - static_cast<float>(tiny ? 2 : t.px(8));
    p.line(circle_x(cx, out, _place), circle_y(cy, out, _place), circle_x(cx, in, _place), circle_y(cy, in, _place), tiny ? 1 : t.px(5), look.ink);
}

// For each step as far as the ring goes for one, also where there is no further, or a mark holds it: that is what the hand did
void Dial::turned(int steps)
{
    if (_options.endless) {
        _place = motion::around(_place + static_cast<float>(steps) * ARC_SWEEP / static_cast<float>(LV_MAX(1, way().count())));
        invalidate();
    }
    Ranged::turned(steps);
}

bool Dial::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag) {
        _from = NAN;
        if (sprung() && held() && touch.phase != Touch::Down) {
            stage()->let_go();
        }
        return false;
    }
    if (_options.endless) {     // It turns with the finger, from wherever the value is
        const int middle = bounds().w / 2;
        const auto angle = [&](int x, int y) { return atan2f(static_cast<float>(x - middle), static_cast<float>(middle - y)) * 57.29578f; };
        const int x = touch.x - touch.dx - middle, y = touch.y - touch.dy - middle;
        if (std::isnan(_from)) {
            if (x * x + y * y < middle * middle / 16 || x * x + y * y > middle * middle * 5 / 4) {
                return false;   // Too near to its middle to turn it, or beside it
            }
            if (!take_dial(0, true)) {
                return true;
            }
            _from = angle(touch.x - touch.dx, touch.y - touch.dy);
            _finger = fraction(value()), _then = value();
        }
        const float by = motion::turn(_from, angle(touch.x, touch.y));
        if (_then != value()) {                                 // The app said another one meanwhile
            _finger = fraction(value());
        }
        _from += by;
        _place = motion::around(_place + by);
        _finger = LV_CLAMP(0.0f, _finger + by / ARC_SWEEP, 1.0f);
        invalidate();
        if (!known()) {
            return true;                                        // As with turns: there is nothing to go on from
        }
        const Ref<Dial> self(this);
        finger_has();
        point(_finger, false);
        if (self) {
            _then = value();
        }
        return true;
    }
    const float start = at(touch.x - touch.dx, touch.y - touch.dy), now = at(touch.x, touch.y);
    if (std::isnan(start)) {
        return false;           // It started in the middle: that may be a scroll
    }
    if (!take_dial(0, true)) {
        return true;
    }
    // Not across the gap from one end to the other
    if (!std::isnan(now) && (!known() || fabsf(now - fraction(value())) < 0.5f)) {
        finger_has();
        point(now, false);
    }
    return true;
}

void Dial::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    const float there = _options.endless ? NAN : at(x, y);
    if (has_dial() && !sprung() && !std::isnan(there)) {
        point(there, true);
    }
}

Ref<Dial> dial(lv_obj_t *parent, DialOptions options)
{
    return make_with<Dial>(parent, std::move(options));
}

// --- Number -------------------------------------------------------------------------------------------------------

Number::Number(lv_obj_t *parent, NumberOptions options)
    : Ranged(parent, options.id, options.label, options.value.value_or(options.min), options.min, options.max, options.step, options.unit, std::move(options.on_change),
             {std::move(options.marks), std::move(options.scale), options.steps, options.default_value, std::move(options.says), options.only_says, false, {}, options.passing, TakesHold::Pickup, options.value.has_value(), options.must_reach})
{
    set_width(options.width);
}

int Number::middle() const
{
    int wide = text_width(theme().fonts.title, widest());
    for (const Mark &one : way().marks()) {
        wide = LV_MAX(wide, theme().metrics.tiny ? 0 : text_width(theme().fonts.small, one.word));
    }
    return wide;
}

Extent Number::measure(int width)
{
    const int high = theme().control(Size::Medium);
    if (width == NATURAL) {
        width = 2 * high + middle() + (theme().metrics.tiny ? 6 : theme().px(32));
        if (!label().empty()) {
            width += text_width(theme().fonts.text, label()) + theme().metrics.gap * 2;
        }
        width = LV_MIN(width, theme().metrics.column());
    }
    return {width, high};
}

int Number::stop_radius(int) const
{
    return theme().control_radius(bounds().h);
}

void Number::paint(Painter &p)
{
    const Colors &colors = theme().colors();
    const int high = bounds().h;
    const int middle = this->middle() + (theme().metrics.tiny ? 6 : theme().px(32));
    const Box box = label().empty() ? bounds() : Box{bounds().w - 2 * high - middle, 0, 2 * high + middle, high};
    if (!label().empty()) {
        p.text(theme().fonts.text, label(), {theme().metrics.tiny ? 0 : theme().px(4), 0, box.x - theme().metrics.gap, high}, Align::Left, colors.background.on);
    }
    Look around = control_look(theme(), theme().skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, behind());
    around.deep = false;
    p.box(box, theme().control_radius(high), around);
    const int size = theme().icon(Size::Small);
    for (const bool more : {false, true}) {
        const bool possible = known() && (more ? value() < max() : value() > min());
        const uint32_t ink = possible ? readable(theme().skin.one_bit() ? 0xFFFFFF : colors.primary.color, around.filled ? around.fill : behind()) : no_further(around.ink, theme(), around.filled ? around.fill : behind());
        p.icon(more ? icons::plus : icons::minus, more ? box.right() - high / 2 : box.x + high / 2, box.cy(), size, ink, 1.4f);
    }
    // On a mark it has the word of that below the number, or a line
    const Mark *on = known() ? way().mark_at(value()) : nullptr;
    const bool tiny = theme().metrics.tiny;
    const int up = way().marks().empty() || tiny ? 0 : theme().px(8);
    p.text(theme().fonts.title, text(), {box.x + high, box.y - up, box.w - 2 * high, high}, Align::Center, around.ink);
    if (on) {
        const uint32_t ground = around.filled ? around.fill : behind(), color = mark_color(theme(), true, ground);
        const Face &small = theme().fonts.small;
        if (tiny || on->word.empty()) {
            const int wide = tiny ? 7 : theme().px(20);
            p.rect({box.cx() - wide / 2, tiny ? box.bottom() - 2 : box.cy() + theme().px(16), wide, tiny ? 1 : LV_MAX(1, theme().px(4))}, 0, color);
        } else {
            p.text(small, on->word, {box.x + high, box.cy() + theme().px(11), box.w - 2 * high, small.cap}, Align::Center, readable(color, ground));
        }
    }
}

void Number::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    if (!has_dial()) {
        return;
    }
    if (x >= bounds().w - bounds().h) {
        nudge(1);
    } else if (x >= (label().empty() ? 0 : bounds().w - 2 * bounds().h - middle() - theme().px(32)) && x < bounds().w - bounds().h - middle()) {
        nudge(-1);
    }
}

Ref<Number> number(lv_obj_t *parent, NumberOptions options)
{
    return make_with<Number>(parent, std::move(options));
}

// --- Rating -------------------------------------------------------------------------------------------------------

static std::function<void(float)> of_whole_ones(std::function<void(int)> told)
{
    return told ? [told = std::move(told)](float value) { told(static_cast<int>(value)); } : std::function<void(float)>();
}

void Rating::on_change(std::function<void(int)> told)
{
    Ranged::on_change(of_whole_ones(std::move(told)));
}

Rating::Rating(lv_obj_t *parent, RatingOptions options)
    : Ranged(parent, options.id.empty() && options.label.empty() ? "rating" : options.id, options.label, static_cast<float>(options.value), 0,
             static_cast<float>(options.max), 1, {}, of_whole_ones(std::move(options.on_change))),
      _icon(options.icon ? options.icon : &icons::star)
{
}

void Rating::describe(std::vector<Affordance> &to) const
{
    Ranged::describe(to);
    to.back().label = label().empty() ? word("rating") : label();
}

Extent Rating::measure(int)
{
    const int each = sizes::RATING.of(theme());
    return {each * static_cast<int>(max()), each};
}

void Rating::paint(Painter &p)
{
    const int count = static_cast<int>(max()), each = bounds().h;
    for (int i = 0; i < count; i++) {
        const bool lit = i < value();
        const int cx = i * each + each / 2, cy = bounds().cy(), size = each * 8 / 10;
        const uint32_t color = lit ? readable(theme().colors().primary.color, behind(), 3) : readable(theme().colors().outline, behind(), theme().skin.one_bit() ? 4.5f : 2);
        if (lit) {
            for (const float inner : {0.75f, 0.5f, 0.25f}) {      // Filled by smaller ones inside
                p.icon(*_icon, cx, cy, to_whole(static_cast<float>(size) * inner), color, 2.4f);
            }
        }
        p.icon(*_icon, cx, cy, size, color, theme().metrics.tiny ? 1 : 1.2f);
    }
}

void Rating::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    const int there = x / LV_MAX(1, bounds().h) + 1;
    if (has_dial()) {
        put(static_cast<float>(there == value() ? there - 1 : there), false);       // The same star again takes it away
    }
}

Ref<Rating> rating(lv_obj_t *parent, RatingOptions options)
{
    return make_with<Rating>(parent, std::move(options));
}

// --- Progress -----------------------------------------------------------------------------------------------------

void Showing::set(float value)
{
    _at.go(within(0, value, 1, _at.target()), theme().normal());        // What isn't a number changes nothing
}

static std::string percent(float value)
{
    return number_text(value * 100, 1, "%");
}

Progress::Progress(lv_obj_t *parent, ProgressOptions options) : Showing(parent, std::move(options.label), options.value), _tone(options.tone)
{
    set_width(options.width);
}

std::string Progress::reads() const
{
    return word("label_and_value", {{"label", label().empty() ? word("progress") : label()}, {"value", percent(value())}});
}

Extent Progress::measure(int width)
{
    const int head = label().empty() ? 0 : head_height(theme());
    return {width == NATURAL ? theme().metrics.column() : width, head + theme().track_width() + (theme().metrics.tiny ? 1 : theme().px(6))};
}

void Progress::paint(Painter &p)
{
    const int head = label().empty() ? 0 : head_height(theme()), high = theme().track_width();
    if (head) {
        slider_head(p, label(), percent(value()), bounds().w, false, theme().metrics.tiny ? 0 : theme().px(2));
    }
    p.track({0, head + (bounds().h - head - high) / 2, bounds().w, high}, 0, at(), theme().tone(_tone).color);
}

Ref<Progress> progress(lv_obj_t *parent, ProgressOptions options)
{
    return make<Progress>(parent, std::move(options));
}

ProgressRing::ProgressRing(lv_obj_t *parent, ProgressRingOptions options) : Showing(parent, {}, options.value), _options(std::move(options))
{
}

std::string ProgressRing::reads() const
{
    return word("label_and_value", {{"label", word("progress")}, {"value", _options.text.empty() ? percent(value()) : _options.text}});
}

Extent ProgressRing::measure(int)
{
    const int size = _options.size ? _options.size : theme().metrics.tiny ? 40 : theme().px(140);
    return {size, size};
}

void ProgressRing::set_text(std::string text)
{
    _options.text = std::move(text);
    invalidate();
}

void ProgressRing::paint(Painter &p)
{
    const int size = bounds().w, width = arc_width(theme(), size), middle = size / 2;
    p.arc_track(middle, middle, middle - 1, width, 0, 360, 0, at(), theme().tone(_options.tone).color);
    const std::string words = _options.text.empty() ? percent(value()) : _options.text;
    const int inner = (size - 2 * width) * 9 / 10;
    const Face &face = theme().metrics.tiny || text_width(theme().fonts.title, words) > inner ? theme().fonts.small : theme().fonts.title;
    p.text(face, words, {middle - inner / 2, 0, inner, size}, Align::Center, theme().colors().background.on);
}

Ref<ProgressRing> progress_ring(lv_obj_t *parent, ProgressRingOptions options)
{
    return make<ProgressRing>(parent, std::move(options));
}

// --- Gauge --------------------------------------------------------------------------------------------------------

Gauge::Gauge(lv_obj_t *parent, GaugeOptions options) : Component(parent, {}, options.label), _options(std::move(options)), _at(*this, within(_options.min, _options.value, _options.max, _options.min))
{
}

void Gauge::set(float value)
{
    _options.value = value;
    invalidate();
    if (std::isfinite(value)) {
        _at.go(LV_CLAMP(_options.min, value, _options.max), theme().slow());
    }
}

std::string Gauge::reads() const
{
    const std::string says = std::isfinite(_options.value) ? number_text(_options.value, _options.step, _options.unit) : word("not_known");
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

Extent Gauge::measure(int)
{
    const int size = _options.size ? _options.size : theme().metrics.tiny ? 60 : theme().px(300);
    return {size, size};
}

void Gauge::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int size = bounds().w, cx = size / 2, cy = size / 2, radius = size / 2 - 1, width = LV_MAX(2, arc_width(t, size) * 2 / 3);
    const float span = LV_MAX(_options.max - _options.min, 0.0001f);
    const auto angle = [&](float value) { return ARC_START + ARC_SWEEP * LV_CLAMP(0.0f, (value - _options.min) / span, 1.0f); };
    if (_options.bands.empty() || t.skin.one_bit()) {
        p.arc(cx, cy, radius, t.skin.one_bit() ? LV_MAX(1, width / 3) : width, ARC_START, ARC_START + ARC_SWEEP, readable(colors.outline, behind(), 2), false);
    }
    float from = _options.min;
    for (const Band &band : _options.bands) {
        if (!t.skin.one_bit()) {
            p.arc(cx, cy, radius, width, angle(from) + (from > _options.min ? 2 : 0), angle(band.to), t.tone(band.tone).color, false);
        }
        from = band.to;
    }
    const int marks = t.metrics.tiny ? 6 : 10;
    for (int i = 0; i <= marks; i++) {
        const float a = ARC_START + ARC_SWEEP * static_cast<float>(i) / static_cast<float>(marks);
        const int outer = radius - width - (t.metrics.tiny ? 1 : t.px(6)), inner = outer - (i % 5 ? t.px(8) : t.px(16));
        p.line(circle_x(cx, outer, a), circle_y(cy, outer, a), circle_x(cx, inner, a), circle_y(cy, inner, a), t.metrics.tiny ? 1 : t.px(i % 5 ? 2 : 4), readable(colors.muted, behind(), 3), false);
    }
    const float a = angle(_at.now());
    const int tip = radius - width - t.px(14), hub = t.metrics.tiny ? 3 : t.px(12);
    const uint32_t needle = t.skin.one_bit() ? 0xFFFFFF : readable(colors.primary.color, behind(), 3);
    if (std::isfinite(_options.value)) {        // It has no needle while it isn't known
        p.line(circle_x(cx, -static_cast<float>(hub) * 1.8f, a), circle_y(cy, -static_cast<float>(hub) * 1.8f, a), circle_x(cx, tip, a), circle_y(cy, tip, a), t.metrics.tiny ? 1 : t.px(6), needle);
    }
    p.disc(cx, cy, hub, needle);
    p.disc(cx, cy, hub / 2, colors.background.color);
    const Face &face = t.metrics.tiny ? t.fonts.small : t.fonts.title;
    const int room = size * 6 / 10;
    const int low = t.metrics.tiny ? size - 2 * face.cap : size * 74 / 100;
    p.text(face, number_text(_options.value, _options.step, _options.unit), {cx - room / 2, low, room, face.cap}, Align::Center, colors.background.on);
    if (!label().empty() && !t.metrics.tiny) {
        p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {cx - room / 2, low + face.cap + t.px(12), room, t.fonts.small.cap}, Align::Center, readable(colors.muted, behind()));
    }
}

Ref<Gauge> gauge(lv_obj_t *parent, GaugeOptions options)
{
    return make<Gauge>(parent, std::move(options));
}

// --- Moving -------------------------------------------------------------------------------------------------------

Moving::Moving(lv_obj_t *parent, uint32_t period, std::string id) : Component(parent, std::move(id), {})
{
    _timer = lv_timer_create([](lv_timer_t *timer) {
        auto *self = static_cast<Moving *>(lv_timer_get_user_data(timer));
        if (self->obj() && lv_obj_is_visible(self->obj())) {
            self->step();
        }
    }, theme().normal() ? period : 250, this);
}

Moving::~Moving()
{
    lv_timer_delete(_timer);
}

Extent Spinner::measure(int)
{
    const int size = theme().icon(_size) * 5 / 4;
    return {size, size};
}

void Spinner::step()
{
    _turn += theme().normal() ? 0.04f : 0.125f;
    _turn -= floorf(_turn);
    invalidate();
}

void Spinner::paint(Painter &p)
{
    p.spinner(bounds().w / 2, bounds().h / 2, bounds().w / 2 - 1, readable(theme().colors().primary.color, behind(), 3), _turn);
}

Ref<Spinner> spinner(lv_obj_t *parent, Size size)
{
    return make<Spinner>(parent, size);
}

Skeleton::Skeleton(lv_obj_t *parent, SkeletonShape shape, int width, int height) : Moving(parent, 80), _shape(shape), _high(height)
{
    set_width(width);
}

Extent Skeleton::measure(int width)
{
    const Theme &t = theme();
    const int high = _high ? _high : _shape == SkeletonShape::Line ? t.fonts.text.cap + (t.metrics.tiny ? 0 : t.px(4)) : t.control(Size::Large);
    return {_shape == SkeletonShape::Circle || width == NATURAL ? high : width, high};
}

void Skeleton::step()
{
    if (theme().normal() && !theme().skin.one_bit()) {
        _phase = (_phase + 1) % (2 * SWELLS);
        invalidate();
    }
}

void Skeleton::paint(Painter &p)
{
    const Theme &t = theme();
    const int radius = _shape == SkeletonShape::Circle ? LV_RADIUS_CIRCLE : _shape == SkeletonShape::Line ? t.control_radius(bounds().h) : t.card_radius();
    if (t.skin.one_bit()) {
        p.frame(bounds(), _shape == SkeletonShape::Circle ? radius : 0, 0xFFFFFF, t.metrics.tiny ? 1 : t.stroke());
        p.veil(bounds());
        return;
    }
    const int swell = _phase < SWELLS ? _phase : 2 * SWELLS - _phase;       // Breathes, all at the same time
    p.rect(bounds(), radius, skeleton_color(t, swell));
}

Ref<Skeleton> skeleton(lv_obj_t *parent, SkeletonShape shape, int width, int height)
{
    return make<Skeleton>(parent, shape, width, height);
}

// --- Stat ---------------------------------------------------------------------------------------------------------

Stat::Stat(lv_obj_t *parent, StatOptions options) : Component(parent, {}, options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void Stat::set(std::string value, std::string change, Tone tone)
{
    _options.value = std::move(value);
    _options.change = std::move(change);
    _options.change_tone = tone;
    resize();
}

void Stat::set_trend(Trend trend)
{
    _options.trend = trend;
    resize();
}

std::string Stat::reads() const
{
    const std::string change = _options.change.empty() || _options.trend == Trend::None ? _options.change : word(_options.trend == Trend::Up ? "up_by" : "down_by", {{"change", _options.change}});
    return joined({label(), _options.value.empty() ? std::string() : _options.value + unit_after(_options.unit), change});
}

static const Face &stat_face(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.title : theme.fonts.display;
}

Extent Stat::measure(int width)
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 3 : t.px(14);
    if (width == NATURAL) {
        const int top = text_width(t.fonts.small, t.skin.capitals ? capitals(label()) : label()) + (_options.icon ? t.icon(Size::Small) + gap : 0);
        const int middle = text_width(stat_face(t), _options.value) + (_options.unit.empty() ? 0 : text_width(t.fonts.text, _options.unit) + gap / 2);
        width = LV_MAX(LV_MAX(top, middle), text_width(t.fonts.small, _options.change) + (_options.trend == Trend::None ? 0 : t.icon(Size::Small))) + 2;
        width = LV_MIN(width, t.metrics.column());
    }
    return {width, t.fonts.small.cap * 2 + stat_face(t).cap + 2 * gap + t.px(6) - (_options.change.empty() ? t.fonts.small.cap + gap : 0)};
}

void Stat::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int gap = t.metrics.tiny ? 3 : t.px(14), w = bounds().w;
    const Face &face = stat_face(t), &small = t.fonts.small;
    const std::string name = t.skin.capitals ? capitals(label()) : label();
    const int icon = _options.icon ? t.icon(Size::Small) + gap / 2 : 0;
    int left = (w - icon - text_width(small, name)) / 2;
    left = LV_MAX(0, left);
    if (_options.icon) {
        p.icon(*_options.icon, left + t.icon(Size::Small) / 2, small.cap / 2 + 1, t.icon(Size::Small), readable(colors.muted, behind()));
    }
    p.text(small, name, {left + icon, 1, w - left - icon, small.cap}, Align::Left, readable(colors.muted, behind()));
    const int top = small.cap + gap + 1;
    const int number = text_width(face, _options.value), unit = _options.unit.empty() ? 0 : text_width(t.fonts.text, _options.unit) + gap / 2;
    const int start = LV_MAX(0, (w - number - unit) / 2);
    p.text(face, _options.value, {start, top, w - unit, face.cap}, Align::Left, colors.background.on);
    if (unit) {     // On the same baseline
        p.text(t.fonts.text, _options.unit, {start + number + gap / 2, top + face.cap - t.fonts.text.cap, unit, t.fonts.text.cap}, Align::Left, readable(colors.muted, behind()));
    }
    if (!_options.change.empty()) {
        const uint32_t color = readable(t.tone(_options.change_tone).color, behind());
        const int size = _options.trend == Trend::None ? 0 : t.icon(Size::Small) * 9 / 10, words = LV_MIN(text_width(small, _options.change) + 1, w - size), from = (w - words - size) / 2;
        if (size) {
            p.icon(_options.trend == Trend::Up ? icons::chevron_up : icons::chevron_down, from + size / 2 - t.px(2), top + face.cap + gap + small.cap / 2, size, color, 1.3f);
        }
        p.text(small, _options.change, {from + size, top + face.cap + gap, words, small.cap}, Align::Left, color);
    }
}

Ref<Stat> stat(lv_obj_t *parent, StatOptions options)
{
    return make<Stat>(parent, std::move(options));
}

// --- Sparkline ----------------------------------------------------------------------------------------------------

Sparkline::Sparkline(lv_obj_t *parent, SparklineOptions options) : Component(parent, {}, options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void Sparkline::set(std::vector<float> values)
{
    _options.values = std::move(values);
    invalidate();
}

void Sparkline::push(float value)
{
    if (!_options.values.empty()) {
        _options.values.erase(_options.values.begin());
    }
    _options.values.push_back(value);
    invalidate();
}

void Sparkline::mark(int index)
{
    _options.marked = index;
    invalidate();
}

std::string said_of(const std::vector<float> &values, float step, const std::string &unit)
{
    const series::Summary all = series::summary_of(values);
    if (!all.count) {
        return word(all.holes ? "not_known" : "no_points");
    }
    const auto text = [&](float value) { return number_text(value, step, unit); };
    const std::string points = word("points", {{"n", std::to_string(all.count)}, {"low", text(all.low)}, {"high", text(all.high)}, {"last", all.ends_in_a_hole && all.count > 1 ? word("not_known") : text(all.last)}});
    return joined({points, all.holes ? word("points_unknown", {{"n", std::to_string(all.holes)}}) : std::string()});
}

std::string Sparkline::reads() const
{
    const std::string says = said_of(_options.values, _options.step, _options.unit);
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

Extent Sparkline::measure(int width)
{
    return {width == NATURAL ? theme().px(160) : width, _options.height ? _options.height : theme().metrics.tiny ? 20 : theme().px(84)};
}

// Values as a line from one side of the box to the other. Nothing is drawn where nobody knew one. `marked` has the mark
static void paint_values(Painter &p, const std::vector<float> &values, float least_step, int marked, Box in, uint32_t color, uint32_t behind)
{
    const Theme &t = p.theme;
    const series::Span all = series::span_of(values, least_step);
    const int count = static_cast<int>(values.size()), thick = t.metrics.tiny ? 1 : t.px(4), dot = t.metrics.tiny ? 1 : t.px(7);
    in = in.inset(dot + 1);
    const float span = LV_MAX(all.high - all.low, 0.0001f);
    const auto x = [&](int i) { return count < 2 ? in.cx() : in.x + in.w * i / (count - 1); };
    const auto y = [&](int i) { return in.bottom() - 1 - to_whole((values[static_cast<size_t>(i)] - all.low) / span * static_cast<float>(in.h - 1)); };
    for (const series::Piece &piece : series::pieces_of(values)) {
        for (int i = piece.from + 1; i <= piece.to; i++) {
            p.line(x(i - 1), y(i - 1), x(i), y(i), thick, color);
        }
        if (piece.from == piece.to) {
            p.disc(x(piece.from), y(piece.from), LV_MAX(1, thick * 3 / 4), color);
        }
    }
    if (marked >= 0 && marked < count && std::isfinite(values[static_cast<size_t>(marked)])) {
        p.disc(x(marked), y(marked), dot, color);
        if (!t.metrics.tiny) {
            p.disc(x(marked), y(marked), dot / 2, behind);
        }
    }
}

void Sparkline::paint(Painter &p)
{
    const std::vector<float> &values = _options.values;
    const int count = static_cast<int>(values.size()), marked = _options.marked >= 0 && _options.marked < count ? _options.marked : count - 1;
    const Theme &t = theme();
    const uint32_t color = readable(tone_color(t, _options.tone), behind(), 3);
    if (!_options.bars) {
        paint_values(p, values, _options.least_step.value_or(0), marked, bounds(), color, behind());
        return;
    }
    const series::Summary all = series::summary_of(values);
    const float least = LV_MIN(0.0f, all.low), span = LV_MAX(LV_MAX(all.high - least, _options.least_step.value_or(0) * series::LEAST_STEPS), 0.0001f);      // They stand on 0, so it is their upper end that goes further
    const Box in = bounds();
    const int gap = LV_MAX(1, in.w / LV_MAX(1, count) / 4);
    for (int i = 0; i < count; i++) {
        const float value = values[static_cast<size_t>(i)];
        if (!std::isfinite(value)) {
            continue;
        }
        const int left = in.w * i / count, right = in.w * (i + 1) / count - gap, top = LV_MIN(in.bottom() - 1 - to_whole((value - least) / span * static_cast<float>(in.h - 1)), in.bottom() - 2);
        const Box bar = {in.x + left, top, right - left, in.bottom() - top};
        const bool last = i == marked;
        if (t.skin.one_bit() && !last) {
            p.frame(bar, 0, color, 1);
        } else {
            p.rect(bar, LV_MIN(t.control_radius(bar.w), t.px(6)), last ? color : past_bar(t, _options.tone, behind()));
        }
    }
}

Ref<Sparkline> sparkline(lv_obj_t *parent, SparklineOptions options)
{
    return make<Sparkline>(parent, std::move(options));
}

// --- Reading ------------------------------------------------------------------------------------------------------

Reading::Reading(lv_obj_t *parent, ReadingOptions options) : Component(parent, !options.id.empty() ? options.id : make_id(options.label).empty() ? "reading" : make_id(options.label), options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void Reading::set(Maybe value)
{
    if (value.has_value() != _options.value.has_value() || value.value_or(0) != _options.value.value_or(0) || !_options.text.empty()) {
        _options.value = value;
        _options.text.clear();
        resize();
        changed();
    }
}

void Reading::set_text(std::string text)
{
    if (text != _options.text || _options.value) {
        _options.text = std::move(text);
        _options.value = Maybe();
        resize();
        changed();
    }
}

void Reading::set_past(std::vector<float> past)
{
    _options.past = std::move(past);
    resize();
}

std::string Reading::text() const
{
    return !known() ? "--" : _options.text.empty() ? number_text(units::rounded(*_options.value, _options.step), _options.step, _options.unit) : _options.text + unit_after(_options.unit);       // What is written is what is told
}

void Reading::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Reading);
    one.enabled = true, one.why_disabled.clear();       // It is as true in something disabled, and there is nothing to disable
    one.unknown = !known();
    one.text = _options.text;
    one.value = _options.value ? units::rounded(*_options.value, _options.step) : 0;
    one.unit = _options.unit;
    to.push_back(std::move(one));
}

std::string Reading::reads() const
{
    const std::string now = known() ? text() : word("not_known");
    const series::Summary all = series::summary_of(_options.past);
    const std::string before = all.count ? word("lately", {{"low", number_text(units::rounded(all.low, _options.step), _options.step)}, {"high", number_text(units::rounded(all.high, _options.step), _options.step, _options.unit)}}) : std::string();
    return joined({label().empty() ? now : word("label_and_value", {{"label", label()}, {"value", now}}), before});
}

int Reading::line() const
{
    return _options.past.empty() ? 0 : theme().metrics.tiny ? 24 : theme().px(110);
}

bool Reading::below(int width) const
{
    const Theme &t = theme();
    return line() && text_width(t.body(), label()) + text_width(t.body(), text()) + line() + 2 * t.words_gap() + 2 > width;
}

Extent Reading::measure(int width)
{
    const Theme &t = theme();
    const int row = t.metrics.tiny ? t.body().cap + 4 : t.control(Size::Small);
    if (width == NATURAL) {
        width = LV_MIN(t.metrics.column(), text_width(t.body(), label()) + text_width(t.body(), text()) + (line() ? line() + t.words_gap() : 0) + t.words_gap() + 2);
    }
    return {width, below(width) ? 2 * row : row};
}

void Reading::paint(Painter &p)
{
    const Theme &t = theme();
    const Face &face = t.body();
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    const bool under = below(bounds().w);
    const int row = under ? bounds().h / 2 : bounds().h, words = LV_MIN(text_width(face, text()) + 1, bounds().w * (label().empty() ? 10 : 7) / 10), wide = under ? bounds().w : line();
    p.text(face, text(), {bounds().w - words, 0, words, row}, Align::Right, known() ? ink : muted);
    const int beside = under || !wide ? 0 : wide + t.words_gap();
    p.text(face, label(), {0, 0, bounds().w - words - t.words_gap() - beside, row}, Align::Left, muted);
    if (wide) {
        const Box place = {under ? 0 : bounds().w - words - beside, under ? row : 0, wide, row};
        const int first = series::newest(static_cast<int>(_options.past.size()), place.w, t.metrics.tiny ? 1 : t.px(3));
        const std::vector<float> newest(_options.past.begin() + first, _options.past.end());
        paint_values(p, newest, _options.least_step.value_or(0), static_cast<int>(newest.size()) - 1, place.inset(0, t.metrics.tiny ? 0 : t.px(6)), readable(tone_color(t, _options.tone), behind(), 3), behind());
    }
}

Ref<Reading> reading(lv_obj_t *parent, ReadingOptions options)
{
    return make<Reading>(parent, std::move(options));
}

} // namespace arx
