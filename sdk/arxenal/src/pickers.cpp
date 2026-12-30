#include "../pickers.hpp"
#include "../parts.hpp"
#include "../letters.hpp"
#include "../sizes.hpp"

#include <cmath>
#include <cstdio>
#include "colour_paint.hpp"

namespace arx {

// These may well have no label. Then what they are is their id.
static std::string id_or(const std::string &id, const std::string &label, const char *what)
{
    return id.empty() && label.empty() ? what : id;
}

// --- Keypad -------------------------------------------------------------------------------------------------------

Keypad::Keypad(lv_obj_t *parent, KeypadOptions options) : Component(parent, id_or(options.id, options.label, "keypad"), options.label), _options(std::move(options)), _shake(*this, 0)
{
    _entered.reserve(32);               // So that it stays in one place
    set_touchable(true);
}

Keypad::~Keypad()
{
    letters::wipe(_entered);
}

std::string Keypad::key_of(int place)
{
    return place < 9 ? std::to_string(place + 1) : place == 9 ? "done" : place == 10 ? "0" : "delete";
}

static int key_size(const Theme &theme)
{
    return sizes::KEYPAD_KEY.of(theme);
}

static int key_gap(const Theme &theme)
{
    return sizes::KEYPAD_GAP.of(theme);
}

static int keypad_head(const Theme &theme)
{
    return sizes::KEYPAD_HEAD.of(theme);
}

Extent Keypad::measure(int)
{
    const int size = key_size(theme()), gap = key_gap(theme());
    if (theme().metrics.tiny) {         // Six beside each other
        return {6 * size * 3 / 2 + 5 * gap, keypad_head(theme()) + 2 * size + 2 * gap};
    }
    return {3 * size + 4 * gap, keypad_head(theme()) + 4 * size + 3 * gap};
}

Box Keypad::stop_box(int stop) const
{
    const int size = key_size(theme()), gap = key_gap(theme()), place = place_of(stop);
    if (theme().metrics.tiny) {
        return {stop % 6 * (size * 3 / 2 + gap), keypad_head(theme()) + gap + stop / 6 * (size + gap), size * 3 / 2, size};
    }
    return {place % 3 * (size + 2 * gap), keypad_head(theme()) + place / 3 * (size + gap), size, size};
}

int Keypad::stop_radius(int stop) const
{
    return theme().control_radius(stop_box(stop).h);
}

void Keypad::clear()
{
    letters::wipe(_entered);
    invalidate();
}

void Keypad::wrong()
{
    letters::wipe(_entered);
    _wrong = true;
    if (const uint32_t ms = theme().slow()) {
        _shake.jump(1);
        _shake.go(0, ms * 3 / 2);
    } else {
        invalidate();
    }
}

void Keypad::activate(int stop)
{
    const int place = place_of(stop);
    _wrong = false;
    if (place == 11) {
        if (!_entered.empty()) {
            _entered.pop_back();
        }
    } else if (place != 9 && _entered.size() < 32) {
        _entered += key_of(place);
    }
    invalidate();
    if (place == 9 || (_options.digits && place != 11 && static_cast<int>(_entered.size()) >= _options.digits)) {
        std::string all = _entered;
        const Ref<Keypad> self(this);
        call_secretly(_options.on_done, all);
        if (self && _entered == all) {
            clear();
        }
        letters::wipe(all);
    }
}

void Keypad::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const int moved = to_whole(sinf(_shake.now() * 6 * 3.14159f) * _shake.now() * static_cast<float>(t.px(16)));
    const int cx = bounds().w / 2 + moved, cy = tiny ? 4 : t.px(20);
    const std::string says = this->says();
    if (_entered.empty() && !says.empty()) {
        p.text(t.fonts.small, says, {-t.px(40), cy - t.px(20), bounds().w + 2 * t.px(40), t.px(40)}, Align::Center, readable(colors.danger.color, behind()));
    } else if (_entered.empty() && !label().empty() && !_wrong) {
        p.text(tiny ? t.fonts.small : t.fonts.text, label(), {-t.px(40), cy - t.px(20), bounds().w + 2 * t.px(40), t.px(40)}, Align::Center, readable(colors.muted, behind()));
    } else if (_options.secret || _options.digits) {
        const int count = _options.digits ? _options.digits : static_cast<int>(_entered.size()), dot = tiny ? 2 : t.px(8), each = LV_MIN(dot * 4, bounds().w / LV_MAX(1, count));
        for (int i = 0; i < count; i++) {
            const int x = cx + each * i - each * (count - 1) / 2;
            if (i >= static_cast<int>(_entered.size())) {
                p.circle(x, cy, dot, LV_MAX(1, t.px(2)), readable(_wrong ? colors.danger.color : colors.outline, behind(), 3));
            } else if (_options.secret) {
                p.disc(x, cy, dot, readable(colors.primary.color, behind(), 3));
            } else {
                p.text(t.fonts.title, _entered.substr(static_cast<size_t>(i), 1), {x - each / 2, cy - t.px(20), each, t.px(40)}, Align::Center, colors.background.on);
            }
        }
    } else {
        p.text(t.fonts.title, _entered, {0, cy - t.px(20), bounds().w, t.px(40)}, Align::Center, colors.background.on);
    }
    for (int i = 0; i < stops(); i++) {
        const Box box = stop_box(i);
        const int place = place_of(i);
        const bool pressed = pressed_stop() == i && (state() & PRESSED), digit = place != 9 && place != 11;
        Look look = control_look(t, tiny || !digit ? (place == 9 ? Variant::Solid : Variant::Ghost) : t.skin.one_bit() ? Variant::Outline : Variant::Soft,
                                 place == 9 ? Tone::Primary : Tone::Neutral, pressed ? PRESSED : 0, behind());
        look.deep = false;
        const Box in = p.box(box, stop_radius(i), look);
        if (digit) {
            p.text(tiny ? t.fonts.small : t.fonts.title, key_of(place), in, Align::Center, look.ink);
        } else if (tiny && place == 11) {
            p.text(t.fonts.small, "<", in, Align::Center, look.ink);
        } else {
            p.icon(place == 9 ? icons::check : icons::backspace, in.cx(), in.cy(), tiny ? 9 : t.icon(Size::Medium), look.ink);
        }
    }
}

void Keypad::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    if (one.label.empty()) {
        one.label = word("keypad");
    }
    for (int i = 0; i < stops(); i++) {
        const std::string key = key_of(place_of(i));
        one.items.push_back({key, key == "done" || key == "delete" ? word(key) : key});
    }
    one.total = stops();
    one.focused = _options.secret ? -1 : focused_stop();       // Where the dial is would tell the digits, one after the other
    to.push_back(std::move(one));
}

Result Keypad::perform(const std::string &, const Operation &operation)
{
    const int now = LV_MAX(0, focused_stop());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = moved_by(now, operation, stops());
        if (to < 0) {
            return Result::BadArguments;
        }
        stage()->turn_to(this, to);
        if (!_options.secret) {
            changed();
        }
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int i = 0; i < stops(); i++) {         // Without an option, the one that is said to be focused. That may be none
        if (operation.option.empty() ? !_options.secret && i == focused_stop() : key_of(place_of(i)) == operation.option) {
            activate(i);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

Ref<Keypad> keypad(lv_obj_t *parent, KeypadOptions options)
{
    return make_with<Keypad>(parent, std::move(options));
}

// --- TimePicker ---------------------------------------------------------------------------------------------------

TimePicker::TimePicker(lv_obj_t *parent, TimeOptions options)
    : Component(parent, id_or(options.id, options.label, "time"), options.label), _options(std::move(options)), _hour(around(_options.hour, 24)), _minute(0), _hours_at(*this, 0), _minutes_at(*this, 0), _seconds_at(*this, 0)
{
    _options.step = LV_CLAMP(1, _options.step, 30);
    _exact = around(_options.minute, 60);
    _minute = _exact / _options.step;
    _options.second = _options.second ? std::optional<int>(around(*_options.second, 60)) : std::nullopt;
    for (const int part : {Hour, Minute, Second}) {
        at(part).jump(static_cast<float>(row(part)));
    }
    set_touchable(true);
}

const char *TimePicker::name_of(int part) { return part == Hour ? "hour" : part == Minute ? "minute" : "second"; }

int TimePicker::first_from(int part) const
{
    while (part < parts() && !can(part)) {
        part++;
    }
    return part;
}

int TimePicker::hour() const
{
    return _hour;
}

int TimePicker::minute() const
{
    return _exact;
}

void TimePicker::set(int hour, int minute)
{
    // A wheel under a finger stays there
    if (!waits(Hour, [this, hour] { set(hour, _exact); })) {
        _hour = around(hour, 24);
        _hours_at.jump(static_cast<float>(_hour));
    }
    if (!waits(Minute, [this, minute] { set(_hour, minute); })) {
        _exact = around(minute, 60);
        _minute = _exact / _options.step;
        _minutes_at.jump(static_cast<float>(_minute));
    }
    changed();
}

void TimePicker::set_second(std::optional<int> second)
{
    const bool there = _options.second.has_value();
    if (there && second && waits(Second, [this, second] { set_second(second); })) {
        return;
    }
    _options.second = second ? std::optional<int>(around(*second, 60)) : std::nullopt;
    _seconds_at.jump(static_cast<float>(row(Second)));
    if (there != second.has_value()) {
        parts_changed();                        // One that is held may be gone
        resize();
    }
    changed();
}

void TimePicker::parts_changed()
{
    if (_part >= parts() || !can(_part)) {
        if (held()) {
            stage()->let_go();
        }
        _part = LV_MIN(_part, parts() - 1);
    }
}

void TimePicker::put(int part, float at)
{
    this->at(part).go(at, theme().normal());
    const int value = around(to_whole(at), rows(part)), exact = part == Minute ? value * _options.step : _exact;
    if (value == row(part) && exact == _exact) {
        return;
    }
    if (part == Second) {
        _options.second = value;
    } else {
        (part == Minute ? _minute : _hour) = value;
        _exact = exact;
    }
    const Ref<TimePicker> self(this);
    const Busy busy(*this);
    const int hours = hour(), minutes = minute(), seconds = _options.second.value_or(-1);     // What an app answers to the first is nothing to tell it in the second
    changed();
    outdated(part);
    _told = true;
    if (part != Second) {
        call(_options.on_change, hours, minutes);
    }
    if (self && seconds >= 0) {
        call(_options.on_time, hours, minutes, seconds);
    }
}

// From 57 with steps of 5, the first step down is 55 and the first one up is 0
void TimePicker::step(int part, int steps)
{
    const bool between = part == Minute && steps < 0 && _exact != _minute * _options.step;
    put(part, roundf(at(part).target()) + static_cast<float>(steps + (between ? 1 : 0)));
}

void TimePicker::turned(int steps)
{
    step(_part, steps);
}

bool TimePicker::next_part()
{
    if (const int next = first_from(_part + 1); next < parts()) {
        _part = next;
        return true;
    }
    return false;
}

static int time_gap(const Theme &theme, int parts) { return theme.metrics.tiny ? (parts > 2 ? 4 : 6) : theme.px(18); }

// Beside the last wheel, for AM and PM
static int half_room(const Theme &theme) { return LV_MAX(text_width(theme.fonts.small, word("am")), text_width(theme.fonts.small, word("pm"))) + (theme.metrics.tiny ? 4 : theme.px(28)); }

// Three have less beside their digits where the screen is too narrow for them
int TimePicker::each() const
{
    const Theme &t = theme();
    const int digits = text_width(t.fonts.title, "00"), wide = digits + (t.metrics.tiny ? 8 : t.px(52));
    if (parts() < 3) {
        return wide;
    }
    const int room = t.metrics.column() - 2 * time_gap(t, 3) - (_options.twelve ? half_room(t) : 0);
    return LV_CLAMP(digits, room / 3, wide);
}

Extent TimePicker::measure(int)
{
    const Theme &t = theme();
    return {parts() * each() + (parts() - 1) * time_gap(t, parts()) + (_options.twelve ? half_room(t) : 0), 3 * wheel_pitch(t)};
}

Box TimePicker::column(int part) const
{
    return {part * (each() + time_gap(theme(), parts())), 0, each(), bounds().h};
}

int TimePicker::part_at(int x) const
{
    int part = Hour;
    while (part + 1 < parts() && x >= column(part + 1).x - theme().px(9)) {
        part++;
    }
    return part;
}

std::optional<Component::PartMark> TimePicker::part_mark(const std::string &part) const
{
    for (int i = 0; i < parts(); i++) {
        if (part == name_of(i)) {
            const int high = wheel_pitch(theme());
            const Box box = column(i);
            return PartMark{{box.x, bounds().cy() - high / 2, box.w, high}, LV_MIN(theme().control_radius(high), theme().px(24))};
        }
    }
    return {};
}

void TimePicker::paint(Painter &p)
{
    const Theme &t = theme();
    const int high = wheel_pitch(t), middle = bounds().cy();
    const auto two = [](int value) { return (value < 10 ? "0" : "") + std::to_string(value); };
    for (int part = 0; part < parts(); part++) {
        const Box box = column(part), window = {box.x, middle - high / 2, box.w, high};
        paint_part(p, can(part), box, [&] {
            paint_window(p, window, behind());
            if (held() && part == _part) {
                p.frame(window, LV_MIN(t.control_radius(high), t.px(24)), t.colors().focus, t.metrics.tiny ? 1 : t.px(3));
            }
            const auto item = [&](int i) { return part == Minute ? two(i * _options.step) : part == Hour && _options.twelve ? std::to_string(around(i + 11, 12) + 1) : two(i); };
            paint_wheel(p, box, at(part).now(), rows(part), true, item, Align::Center, behind());
        });
    }
    const int dot = t.metrics.tiny ? 1 : t.px(4);
    for (int part = 0; part + 1 < parts(); part++) {
        const int x = (column(part).right() + column(part + 1).x) / 2;
        for (const int off : {-1, 1}) {
            p.disc(x, middle + off * t.fonts.title.cap / 3, dot, t.colors().background.on);
        }
    }
    if (_options.twelve) {
        const int left = column(parts() - 1).right();
        p.text(t.fonts.small, word(_hour < 12 ? "am" : "pm"), {left, 0, bounds().w - left, bounds().h}, Align::Right, readable(t.colors().muted, behind()));
    }
}

bool TimePicker::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _drag.down(at(part_at(touch.x)).now());
    } else if (touch.phase == Touch::Drag && (taken_before() || LV_ABS(touch.dy) >= LV_ABS(touch.dx))) {
        const int part = part_at(touch.x - touch.dx);
        if (!can(part)) {
            return false;
        }
        if (!take_dial(0, true)) {
            return true;
        }
        _part = part;
        finger_has(part);
        at(part).jump(_drag.to(touch.dy, wheel_pitch(theme()), rows(part), true));
        return true;
    } else if (touch.phase == Touch::Up && has_finger(_part)) {
        put(_part, nearest_row(at(_part).now(), 0, true));
    } else if (touch.phase == Touch::Cancel) {          // Something came between: it is what it was
        for (int part = 0; part < parts(); part++) {
            at(part).go(nearest_turn(at(part).now(), row(part), rows(part)), theme().normal());
        }
    }
    return false;
}

void TimePicker::tapped(int x, int y)
{
    Component::tapped(x, y);
    if (!has_dial()) {
        return;
    }
    const int part = part_at(x);
    if (!can(part)) {
        return;
    }
    _part = part;
    invalidate();
    const int rows = to_whole(static_cast<float>(y - bounds().cy()) / static_cast<float>(wheel_pitch(theme())));
    if (rows) {
        turned(rows);
    }
}

void TimePicker::describe(std::vector<Affordance> &to) const
{
    static const char *const alone[] = {"hours", "minutes", "seconds"}, *const beside[] = {"part_hours", "part_minutes", "part_seconds"};
    for (int part = 0; part < parts(); part++) {
        Affordance one = about(Kind::Range);
        const std::string name = name_of(part);
        one.id += "-" + name;
        one.label = one.label.empty() ? heard_name(name, word(alone[part])) : word("label_and_part", {{"label", one.label}, {"part", heard_name(name, word(beside[part]))}});
        one.value = static_cast<float>(part == Hour ? hour() : part == Minute ? minute() : row(Second));
        one.max = static_cast<float>(part == Hour ? 23 : part == Minute ? LV_MAX(60 / _options.step * _options.step - _options.step, _exact) : 59);
        one.step = static_cast<float>(part == Minute ? _options.step : 1);
        say_off(one, name);
        to.push_back(std::move(one));
    }
}

Result TimePicker::perform(const std::string &which, const Operation &operation)
{
    const int part = which == id() + "-minute" ? Minute : which == id() + "-second" ? Second : Hour;
    if (operation.op == Op::Nudge) {
        _told = false;
        step(part, operation.delta % rows(part));
        return _told ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || !(operation.value >= 0 && operation.value < (part == Hour ? 24 : 60))) {
        return Result::BadArguments;
    }
    put(part, floorf(operation.value / static_cast<float>(part == Minute ? _options.step : 1)));
    return Result::Done;
}

Ref<TimePicker> time_picker(lv_obj_t *parent, TimeOptions options)
{
    return make_with<TimePicker>(parent, std::move(options));
}

// --- ColorPicker --------------------------------------------------------------------------------------------------

static constexpr float LIGHT_START = 225, LIGHT_SWEEP = 270;

uint32_t ColorPicker::color_of(int hue, int light)
{
    const auto part = [&](int shift) {
        const float at = fabsf(static_cast<float>(around(hue + shift, 360)) / 60 - 3) - 1;      // 1 around its own hue, 0 on the other side
        return LV_CLAMP(0.0f, at, 1.0f);
    };
    const float red = part(0), green = part(240), blue = part(120), way = static_cast<float>(LV_CLAMP(0, light, 100)) / 50;
    const auto mixed = [&](float pure) { return static_cast<uint32_t>(lroundf(255 * (way <= 1 ? pure * way : pure + (1 - pure) * (way - 1)))); };
    return mixed(red) << 16 | mixed(green) << 8 | mixed(blue);
}

ColorPicker::ColorPicker(lv_obj_t *parent, ColorOptions options) : Component(parent, id_or(options.id, options.label, "color"), options.label), _options(std::move(options))
{
    put_hsl(static_cast<float>(around(_options.hue, 360)), _options.saturation < 0 ? 100.0f : static_cast<float>(LV_MIN(_options.saturation, 100)), static_cast<float>(LV_CLAMP(0, _options.light, 100)));
    _alpha = _options.alpha < 0 ? 255 : colour::alpha_at(LV_MIN(_options.alpha, 100));
    set_touchable(true);
}

// The square is of HSV, all else of HSL
void ColorPicker::put_hsl(float hue, float saturation, float light)
{
    _hue = hue;
    _saturation = saturation;
    _third = light;
    if (is_square()) {
        const float half = light / 100, reach = saturation / 100 * LV_MIN(half, 1 - half), value = half + reach;
        _saturation = value > 0 ? 200 * reach / value : 0;
        _third = 100 * value;
        _kept = {_saturation, _third, saturation};
    }
}

// What the app says it is. What a finger has goes by the finger, and what this says of it waits
void ColorPicker::be(const Fine &now, const std::function<void()> &again)
{
    bool has[4];
    for (int part = 0; part < 4; part++) {
        has[part] = waits(part, again);
    }
    _hue = has[0] ? _hue : now.hue, _saturation = has[1] ? _saturation : now.saturation, _third = has[2] ? _third : now.third, _alpha = has[3] ? _alpha : now.alpha;
    invalidate();
    changed();
}

void ColorPicker::set(int hue, int light)
{
    const Fine was = {_hue, _saturation, _third, _alpha};
    put_hsl(static_cast<float>(around(hue, 360)), is_square() ? static_cast<float>(saturation()) : _saturation, static_cast<float>(LV_CLAMP(0, light, 100)));
    const Fine now = {_hue, _saturation, _third, _alpha};
    _hue = was.hue, _saturation = was.saturation, _third = was.third;
    be(now, [this, hue, light] { set(hue, light); });
}

void ColorPicker::set_rgba(uint32_t rgba)
{
    if (rgba == this->rgba()) {
        for (const int part : {0, 1, 2, 3}) {
            outdated(part);     // It is what a finger says
        }
        return;                 // It may be written with a hue that a grey doesn't have
    }
    const uint32_t rgb = colour::rgb_of(rgba);
    Fine now = {};
    if (is_square()) {
        const colour::Hsv hsv = colour::to_hsv(rgb);
        now = {hsv.h, 100 * hsv.s, 100 * hsv.v, 0};
    } else {
        const colour::Hsl hsl = colour::to_hsl(rgb);
        now = {hsl.h, 100 * hsl.s, 100 * hsl.l, 0};
    }
    if (is_lamp() || (_options.layout == ColorLayout::Ring && _options.saturation < 0)) {
        now.hue = static_cast<float>(around(to_whole(now.hue), 360)), now.saturation = 100, now.third = roundf(now.third);
    }
    now.alpha = _options.alpha < 0 ? 255 : colour::alpha_of(rgba);
    // One colour is the value of all parts. If it is the same as now but for what a finger has, it says nothing new of the others: it may be what the app was told a moment ago, and read from a colour these would come out a little different
    if (says_nothing_of_others(rgba, now)) {
        now = {_hue, _saturation, _third, _alpha};
    }
    be(now, [this, rgba] { set_rgba(rgba); });
}

// Whether that colour is what this has now, but for the parts that a finger has
bool ColorPicker::says_nothing_of_others(uint32_t rgba, const Fine &read) const
{
    const uint32_t rgb = colour::rgb_of(rgba);
    if (has_finger(3)) {
        return rgb == color();
    }
    if (_options.alpha >= 0 && colour::alpha_of(rgba) != _alpha) {
        return false;
    }
    if (has_finger(1) && has_finger(2)) {               // Both ways on the square: whether it is of this hue
        const uint32_t same = colour::from_hsv({_hue, read.saturation / 100, read.third / 100});
        const auto near = [&](int shift) { return LV_ABS(static_cast<int>(same >> shift & 255) - static_cast<int>(rgb >> shift & 255)) <= 2; };
        return near(16) && near(8) && near(0);
    }
    const What what = has_finger(0) ? What::Hue : has_finger(1) ? What::Saturation : What::Third;
    for (int i = 0; has_finger(static_cast<int>(what)) && i <= (what == What::Hue ? 359 : 100); i++) {
        if ((is_lamp() ? color_of(what == What::Hue ? i : hue(), what == What::Hue ? light() : i) : color_with(what, static_cast<float>(i))) == rgb) {
            return true;
        }
    }
    return false;
}

std::string ColorPicker::name_of(What what) const
{
    const std::string name = word_of(what);
    return name == "lightness" ? "light" : name == "color_value" ? "value" : name;
}

int ColorPicker::first_from(int index) const
{
    while (index < parts() && !can(part_at(index))) {
        index++;
    }
    return index;
}

// Which part a hand has that took hold there. Of the two ways on a square one may be dim, and then it is the other one
int ColorPicker::part_in(int grip) const
{
    const What what = part_at(grip);
    return can(what) ? grip : index_of(what == What::Saturation ? What::Third : What::Saturation);
}

void ColorPicker::parts_changed()
{
    if (held() && !can(part_at(_part))) {
        stage()->let_go();
    }
}

int ColorPicker::hue() const
{
    return around(to_whole(_hue), 360);
}

int ColorPicker::saturation() const
{
    if (!is_square()) {
        return to_whole(_saturation);
    }
    if (_saturation == _kept.saturation && _third == _kept.third) {
        return to_whole(_kept.was);         // Black and white are the same with any
    }
    const float value = _third / 100, light = value * (1 - _saturation / 200), room = LV_MIN(light, 1 - light);
    return room > 0 ? to_whole(100 * (value - light) / room) : 0;
}

int ColorPicker::light() const
{
    return to_whole(is_square() ? _third * (1 - _saturation / 200) : _third);
}

uint32_t ColorPicker::color() const
{
    if (_options.layout == ColorLayout::Ring && _options.saturation < 0) {
        return color_of(hue(), light());
    }
    return color_with(What::Alpha, 0);
}

// The colour if one of its parts were another
uint32_t ColorPicker::color_with(What what, float value) const
{
    const float h = what == What::Hue ? value : _hue, s = (what == What::Saturation ? value : _saturation) / 100, x = (what == What::Third ? value : _third) / 100;
    return is_square() ? colour::from_hsv({h, s, x}) : colour::from_hsl({h, s, x});
}

int ColorPicker::parts() const
{
    return 2 + (_options.layout != ColorLayout::Ring || _options.saturation >= 0) + (_options.alpha >= 0);
}

ColorPicker::What ColorPicker::part_at(int index) const
{
    const bool saturation = _options.layout != ColorLayout::Ring || _options.saturation >= 0;
    static constexpr What all[] = {What::Hue, What::Saturation, What::Third, What::Alpha};
    return all[index && !saturation ? index + 1 : index];
}

int ColorPicker::index_of(What what) const
{
    for (int i = 0; i < parts(); i++) {
        if (part_at(i) == what) {
            return i;
        }
    }
    return 0;
}

int ColorPicker::value_of(What what) const
{
    return what == What::Hue ? hue() : what == What::Alpha ? alpha() : to_whole(what == What::Saturation ? _saturation : _third);
}

const char *ColorPicker::word_of(What what) const
{
    return what == What::Hue ? "hue" : what == What::Saturation ? "saturation" : what == What::Alpha ? "alpha" : is_square() ? "color_value" : "lightness";
}

void ColorPicker::put(What what, float value, What other, float other_value)
{
    const auto one = [&](What part, float to) {
        const int whole = part == What::Hue ? around(static_cast<int>(to), 360) : static_cast<int>(LV_CLAMP(0.0f, to, 100.0f));
        if (whole == value_of(part)) {
            return false;
        }
        outdated(static_cast<int>(part));
        switch (part) {
        case What::Hue: _hue = static_cast<float>(whole); break;
        case What::Saturation: _saturation = static_cast<float>(whole); break;
        case What::Third: _third = static_cast<float>(whole); break;
        case What::Alpha: _alpha = colour::alpha_at(whole); break;
        }
        return true;
    };
    const int before = value_of(what);
    const bool first = one(what, value), second = other_value >= 0 && one(other, other_value);
    if (!first && !second) {
        return;
    }
    if (!is_lamp() || theme().metrics.tiny) {
        invalidate();
    } else {        // The ring itself stays as it is
        const int middle = bounds().w / 2, inner = to_whole(hues()) - ring() / 2, now = value_of(what);
        if (what == What::Hue && LV_ABS(now - before) < 180) {
            invalidate(arc_box(middle, middle, to_whole(hues()), static_cast<float>(before), static_cast<float>(now), ring()));
        } else if (what == What::Hue) {
            invalidate();
        }
        invalidate({middle - inner, middle - inner, 2 * inner, 2 * inner});
    }
    changed();
    tell();
}

void ColorPicker::tell()
{
    const Ref<ColorPicker> self(this);
    call(_options.on_change, PickedColor{color(), hue(), saturation(), light(), alpha()});
    if (self) {
        call(_options.on_rgba, rgba());
    }
}

void ColorPicker::turned(int steps)
{
    const What what = part_at(_part);
    put(what, static_cast<float>(value_of(what) + steps * (what == What::Hue ? 4 : 2)));
}

bool ColorPicker::next_part()
{
    const int next = first_from(_part + 1);
    if (next >= parts()) {
        return false;
    }
    _part = next;
    return true;
}

static int square_side(const Theme &theme, int size)
{
    return size * (theme.metrics.tiny ? 50 : 56) / 100;
}

static int color_row(const Theme &theme)
{
    return theme.metrics.tiny ? 10 : theme.px(52);
}

Extent ColorPicker::measure(int)
{
    const Metrics &m = theme().metrics;
    if (_options.layout == ColorLayout::Sliders) {
        return {_options.size ? _options.size : m.column(), color_row(theme()) * (parts() + 1) + (m.tiny ? 0 : theme().px(8))};
    }
    const int size = _options.size ? _options.size : LV_MIN(m.width, m.height) - (m.tiny ? 2 : 2 * theme().px(30));
    if (is_square() && label().empty() && !m.tiny) {
        return {size, square_top() + square_side(theme(), size) + theme().px(72)};
    }
    return {size, size};
}

// With a label it is as high as wide, to be in the middle of a circle. Without one it takes no more room than it needs.
int ColorPicker::square_top() const
{
    const int size = bounds().w;
    return theme().metrics.tiny ? (size - square_side(theme(), size)) / 2 + 1 : label().empty() ? theme().px(22) : (size - square_side(theme(), size)) / 2;
}

float ColorPicker::less() const
{
    return theme().metrics.tiny ? 1 : LV_MIN(1.0f, static_cast<float>(bounds().w) / static_cast<float>(theme().px(280)));
}

// With the line around the handle while it is held, and half of how thick that is
float ColorPicker::hues() const
{
    const Theme &t = theme();
    const float middle = static_cast<float>(bounds().w) / 2;
    return t.metrics.tiny ? middle - 2 - static_cast<float>(ring()) / 2 : middle - static_cast<float>(handle_radius(t, ring())) - static_cast<float>(t.px(8)) * less() - static_cast<float>(t.px(3)) / 2;
}

int ColorPicker::ring() const
{
    return theme().metrics.tiny ? 5 : bounds().w / 11;
}

int ColorPicker::stop_radius(int) const
{
    return _options.layout == ColorLayout::Ring ? LV_RADIUS_CIRCLE : LV_MIN(theme().card_radius(), theme().px(16));
}

// The square has corners, which a round screen has no room for beyond what is drawn
Box ColorPicker::stop_box(int) const
{
    if (!is_square() || theme().metrics.tiny) {
        return bounds();
    }
    const Box square = area(What::Third), last = area(part_at(parts() - 1) == What::Alpha ? What::Alpha : What::Hue);
    const int by = theme().px(14);
    return {square.x - by, square.y - by, last.right() - square.x + 2 * by, square.h + 2 * by};
}

// In a ring around the handle, on a square along the way that it goes, and else around the band
std::optional<Component::PartMark> ColorPicker::part_mark(const std::string &part) const
{
    int index = 0;
    while (index < parts() && name_of(part_at(index)) != part) {
        index++;
    }
    if (index >= parts()) {
        return {};
    }
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const What what = part_at(index);
    if (_options.layout == ColorLayout::Ring) {
        const int middle = bounds().w / 2, thumb = handle_radius(t, ring()), radius = to_whole(hues() + static_cast<float>(ring()) / 2);
        if (tiny && index) {                            // Its number is all that there is of it
            const int half = t.fonts.small.cap;
            return PartMark{{middle - 2 * half, middle - half, 4 * half + 1, 2 * half + 1}, 0};
        }
        const float away = static_cast<float>(index ? radius - ring() - to_whole(static_cast<float>(t.px(28)) * less()) - t.px(12) / 2 : radius - ring() / 2);
        const float angle = index ? arc_start(index - 1) + arc_sweep() * static_cast<float>(value_of(what)) / 100 : static_cast<float>(hue());
        return PartMark{{circle_x(middle, away, angle) - thumb, circle_y(middle, away, angle) - thumb, 2 * thumb + 1, 2 * thumb + 1}, LV_RADIUS_CIRCLE};
    }
    const Box box = area(what);
    if (is_square() && (what == What::Saturation || what == What::Third)) {
        return line_mark(t, box, box.x + to_whole(_saturation * static_cast<float>(box.w) / 100), box.bottom() - to_whole(_third * static_cast<float>(box.h) / 100), what == What::Third);
    }
    return PartMark{box, LV_MIN(box.w, box.h) / 2};
}

void ColorPicker::paint(Painter &p)
{
    _options.layout == ColorLayout::Ring ? paint_ring(p) : paint_areas(p);
}

// The arcs are beside each other at the same distance from the middle. One of them is as it always was.
float ColorPicker::arc_sweep() const
{
    return parts() == 2 ? LIGHT_SWEEP : 360.0f / static_cast<float>(parts() - 1) - 32;
}

float ColorPicker::arc_start(int arc) const
{
    return parts() == 2 ? LIGHT_START : 180 + 16 + static_cast<float>(arc) * 360 / static_cast<float>(parts() - 1);
}

void ColorPicker::paint_ring(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int size = bounds().w, middle = size / 2, wide = ring(), radius = to_whole(hues() + static_cast<float>(wide) / 2), thumb = handle_radius(t, wide);
    const auto close = [&](float at_466) { return to_whole(static_cast<float>(t.px(at_466)) * less()); };
    constexpr int EACH = 6;
    for (int from = 0; from < 360; from += EACH) {
        if (bit) {
            const bool long_one = from % 30 == 0;
            p.line(circle_x(middle, static_cast<float>(radius), static_cast<float>(from)), circle_y(middle, static_cast<float>(radius), static_cast<float>(from)),
                   circle_x(middle, static_cast<float>(radius - wide / (long_one ? 1 : 2)), static_cast<float>(from)),
                   circle_y(middle, static_cast<float>(radius - wide / (long_one ? 1 : 2)), static_cast<float>(from)), tiny ? 1 : t.px(long_one ? 4 : 2), 0xFFFFFF, false);
        } else {
            // A little further than its own part, so that no gap shows between two
            p.arc(middle, middle, radius, wide, static_cast<float>(from), static_cast<float>(from + EACH) + 0.7f, color_of(from + EACH / 2, 50), false);
        }
    }
    const uint32_t now = color();
    const auto handle = [&](float angle, int from_middle, uint32_t fill, int part) {
        const int x = circle_x(middle, static_cast<float>(from_middle), angle), y = circle_y(middle, static_cast<float>(from_middle), angle);
        paint_part(p, can(part_at(part)), {x - thumb, y - thumb, 2 * thumb + 1, 2 * thumb + 1}, [&] { paint_handle(p, x, y, thumb, fill, _part == part && held()); });
    };
    handle(static_cast<float>(hue()), radius - wide / 2, color_of(hue(), 50), 0);
    if (tiny) {
        if (_options.empty_middle) {
            return;
        }
        const What what = part_at(_part);
        p.text(t.fonts.small, (is_lamp() ? "" : letter_of(what)) + std::to_string(value_of(what)), bounds(), Align::Center, 0xFFFFFF);
        return;
    }
    // The others, each from nothing to all of it. How light it is goes from black over the colour to white.
    const int inner = radius - wide - close(28), thin = t.px(12);
    const int steps = parts() == 2 ? 18 : 12;
    for (int i = 1; i < parts(); i++) {
        const What what = part_at(i);
        const float start = arc_start(i - 1), sweep = arc_sweep();
        for (int k = 0; k < steps; k++) {
            const float from = start + sweep * static_cast<float>(k) / static_cast<float>(steps), to = start + sweep * static_cast<float>(k + 1) / static_cast<float>(steps);
            const float share = static_cast<float>(2 * k + 1) / static_cast<float>(2 * steps), over = k + 1 < steps ? 0.8f : 0;
            if (bit) {
                p.arc(middle, middle, inner, LV_MAX(1, thin * (k + 1) / steps), from, to, 0xFFFFFF, false);
            } else if (what == What::Alpha) {
                const uint32_t part = colour::with_alpha(now, to_whole(255 * share));
                p.arc(middle, middle, inner, thin / 2, from, to + over, colour::over(part, chequer(k & 1)), false);
                p.arc(middle, middle, inner - thin / 2, thin - thin / 2, from, to + over, colour::over(part, chequer(!(k & 1))), false);
            } else {
                p.arc(middle, middle, inner, thin, from, to + over, _options.saturation < 0 ? color_of(hue(), 100 * (2 * k + 1) / (2 * steps)) : color_with(what, 100 * share), false);
            }
        }
        handle(start + sweep * static_cast<float>(value_of(what)) / 100, inner - thin / 2, what == What::Alpha ? colour::over(rgba(), chequer(false)) : now, i);
    }
    const int core = inner - thin - close(40);
    if (!is_lamp()) {
        if (!bit) {
            paint_over_chequers(p, {middle - core, middle - core, 2 * core + 1, 2 * core + 1}, core, now, static_cast<float>(_alpha) / 255, static_cast<float>(_alpha) / 255);
            p.circle(middle, middle, core, LV_MAX(1, t.px(2)), picker_line(t, behind()));
        }
        if (!_options.empty_middle) {
            paint_words(p, {middle - core * 9 / 10, middle - t.px(30), core * 18 / 10, t.px(60)});
        }
        return;
    }
    if (bit) {
        const std::string number = std::to_string(hue()) + "\xC2\xB0";
        const int half = inner - thin - t.px(4);
        if (!_options.empty_middle && text_width(t.fonts.title, number) <= 2 * half) {
            p.text(t.fonts.title, number, bounds(), Align::Center, 0xFFFFFF);
        } else if (!_options.empty_middle) {
            write_whole(p, number, {middle - half, middle - half, 2 * half, 2 * half}, 0xFFFFFF);
        }
    } else {
        p.disc(middle, middle, core, now);
        p.circle(middle, middle, core, LV_MAX(1, t.px(2)), picker_line(t, behind()));
        if (!_options.empty_middle) {
            write_whole(p, label(), {middle - core * 8 / 10, middle - core * 6 / 10, core * 16 / 10, core * 12 / 10}, readable(contrast(now, 0xFFFFFF) > 3 ? 0xFFFFFF : 0x000000, now));
        }
    }
}

// In the middle of the ring: what the dial sets while it is held, or else what it is
void ColorPicker::paint_words(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool bit = t.skin.one_bit();
    const uint32_t ink = bit ? 0xFFFFFF : colour::ink_on(colour::over(rgba(), 0xCCCCCC));
    const What what = part_at(_part);
    const std::string number = std::to_string(value_of(what)) + (what == What::Hue ? "\xC2\xB0" : "%");
    const std::string first = held() ? written_of(what) : label(), second = held() ? number : bit ? color_words(rgba()) : "";
    if (second.empty()) {
        write_whole(p, first, box, ink);
        return;
    }
    // The number goes before the name of what it is of
    const Face &face = held() && text_width(t.fonts.text, second) <= box.w ? t.fonts.text : t.fonts.small;
    const bool both = !(held() && first.empty()) && text_width(t.fonts.small, first) <= box.w && text_width(face, second) <= box.w;
    if (both) {
        p.text(t.fonts.small, first, {box.x, box.y, box.w, box.h / 2}, Align::Center, ink);
    }
    if (text_width(face, second) <= box.w) {
        p.text(face, second, both ? Box{box.x, box.y + box.h / 2, box.w, box.h / 2} : box, Align::Center, ink);
    }
}

// Three dots would say nothing in a place as small as this
bool ColorPicker::write_whole(Painter &p, const std::string &words, Box box, uint32_t ink) const
{
    const Theme &t = theme();
    for (const int lines : {1, 2}) {
        for (const Face *face : {&t.fonts.text, &t.fonts.small}) {
            const std::vector<std::string> all = wrap_text(*face, words, box.w, lines);
            size_t letters = 0;
            for (const std::string &one : all) {
                letters += one.size();
            }
            const int high = (static_cast<int>(all.size()) - 1) * face->line + face->cap;
            // Whole words: what is between two lines is one space
            const bool whole = lines == 1 ? text_width(*face, words) <= box.w : all.size() == 2 && letters + 1 == words.size() && words[all[0].size()] == ' ' && text_width(*face, all[1]) <= box.w;
            if (whole && high <= box.h && !words.empty()) {
                p.lines(*face, all, {box.x, box.cy() - high / 2, box.w, high + face->cap}, Align::Center, ink);
                return true;
            }
        }
    }
    return false;
}

// The square and its bars are in the middle of a square, which fits a circle. Sliders are below each other.
Box ColorPicker::area(What what) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int size = bounds().w, bars = parts() - 2;
    if (is_square()) {
        const int side = square_side(t, size), bar = LV_MAX(5, size * 85 / 1000), gap = LV_MAX(3, size * 4 / 100);
        const int left = (size - side - bars * (gap + bar)) / 2, top = square_top();
        return what == What::Hue ? Box{left + side + gap, top, bar, side} : what == What::Alpha ? Box{left + side + 2 * gap + bar, top, bar, side} : Box{left, top, side, side};
    }
    const int high = tiny ? 7 : t.px(26), row = color_row(t), edge = tiny ? 1 : t.px(12), letter = text_width(t.body(), "G") + (tiny ? 3 : t.px(12)), number = text_width(t.fonts.small, "000%") + (tiny ? 2 : t.px(12));
    return {edge + letter, bounds().h - (parts() - index_of(what)) * row + (row - high) / 2, size - 2 * edge - letter - number, high};
}

void ColorPicker::paint_areas(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const uint32_t ink = t.colors().background.on, now = color(), pure = color_of(hue(), 50);
    const What held_part = part_at(_part);
    const bool holds = held();
    const auto unit = [](What what) { return what == What::Hue ? "\xC2\xB0" : "%"; };
    for (int i = 0; i < parts(); i++) {
        const What what = part_at(i);
        const Box box = area(what);
        if (is_square() && what == What::Saturation) {
            if (bit) {
                p.rect(box, 0, 0x000000);
                p.frame(box, 0, 0xFFFFFF, tiny ? 1 : t.px(2));
            } else {                    // Down to black, which is what a gradient does exactly
                const int strips = LV_MIN(box.w, 32);
                for (int k = 0; k < strips; k++) {
                    const int from = box.w * k / strips, to = box.w * (k + 1) / strips;
                    p.blend({box.x + from, box.y, to - from, box.h}, 0x000000, colour::from_hsv({_hue, static_cast<float>(k) / static_cast<float>(strips - 1), 1}), true);
                }
            }
            const int x = box.x + to_whole(_saturation * static_cast<float>(box.w) / 100), y = box.bottom() - to_whole(_third * static_cast<float>(box.h) / 100);
            const int line = tiny ? 1 : t.px(3);
            if (holds && held_part != What::Hue && held_part != What::Alpha) {      // Along which way it goes
                const Box way = held_part == What::Saturation ? Box{box.x, y - line / 2, box.w, line} : Box{x - line / 2, box.y, line, box.h};
                p.rect(way, 0, bit ? 0xFFFFFF : colour::ink_on(now));
            }
            const int radius = tiny ? 2 : t.px(14);
            paint_part(p, can(What::Saturation) || can(What::Third), {x - radius, y - radius, 2 * radius + 1, 2 * radius + 1}, [&] { paint_handle(p, x, y, radius, now, holds && held_part != What::Hue && held_part != What::Alpha, room_beside(x)); });
            continue;
        }
        if (is_square() && what == What::Third) {
            continue;
        }
        Band band = what == What::Hue ? hue_band() : what == What::Alpha ? Band{{now}, true} : Band{};
        if (band.colors.empty()) {
            for (const float at : {0.0f, 50.0f, 100.0f}) {
                band.colors.push_back(color_with(what, at));
            }
        }
        paint_band(p, box, band);
        const lv_point_t at = band_point(t, box, static_cast<float>(value_of(what)) / (what == What::Hue ? 359 : 100));
        const int radius = tiny ? 2 : t.px(is_square() ? 14 : 13);
        paint_part(p, can(what), {at.x - radius, at.y - radius, 2 * radius + 1, 2 * radius + 1}, [&] { paint_handle(p, at.x, at.y, radius, what == What::Hue ? pure : what == What::Alpha ? colour::over(rgba(), chequer(false)) : now, holds && held_part == what, room_beside(at.x)); });
        if (!is_square()) {
            const int row = color_row(t), top = box.cy() - row / 2;
            const Box all = {0, top, bounds().w, row};
            paint_part(p, can(what), {0, top, box.x, row}, [&] { p.text(t.body(), letter_of(what), {tiny ? 1 : t.px(12), all.y, box.x, all.h}, Align::Left, ink); });
            paint_part(p, can(what), {box.right(), top, all.right() - box.right(), row}, [&] { p.text(t.fonts.small, std::to_string(value_of(what)), {box.right(), all.y, bounds().w - box.right() - (tiny ? 1 : t.px(12)), all.h}, Align::Right, ink); });
        }
    }
    const std::string called = tiny ? letter_of(held_part) : written_of(held_part);
    const std::string number = holds && is_square() ? called + (called.empty() ? "" : " ") + std::to_string(value_of(held_part)) + unit(held_part) : color_words(rgba());
    if (is_square()) {
        const Box square = area(What::Third);
        if (tiny) {
            p.text(t.fonts.small, number, {-t.px(60), square.bottom() + 2, bounds().w + 2 * t.px(60), bounds().h - square.bottom() - 2}, Align::Center, ink);
            return;
        }
        const int below = square.bottom() + t.px(32), high = LV_MAX(t.px(34), t.fonts.text.cap + t.px(8)), wide = text_width(t.fonts.text, number), swatch = bit ? 0 : t.px(44);
        const int left = (bounds().w - wide - swatch - (swatch ? t.px(12) : 0)) / 2;
        if (swatch) {
            paint_swatch(p, {left, below, swatch, high}, LV_MIN(t.control_radius(high), t.px(12)), rgba(), behind());
        }
        p.text(t.fonts.text, number, {left + (swatch ? swatch + t.px(12) : 0), below, wide + 1, high}, Align::Left, ink);
        p.text(t.fonts.text, label(), {bounds().w / 5, 0, bounds().w * 3 / 5, square.y - t.px(20)}, Align::Center, ink);
        return;
    }
    const int row = color_row(t), edge = tiny ? 1 : t.px(12), wide = text_width(t.body(), number) + 1, swatch = bit ? 0 : t.px(44), high = t.px(34);
    if (swatch) {
        paint_swatch(p, {bounds().w - edge - swatch, (row - high) / 2, swatch, high}, LV_MIN(t.control_radius(high), t.px(12)), rgba(), behind());
    }
    const int right = bounds().w - edge - swatch - (swatch ? t.px(12) : 0);
    p.text(t.body(), number, {right - wide, 0, wide, row}, Align::Right, ink);
    p.text(t.body(), label(), {edge, 0, right - wide - edge - t.metrics.gap, row}, Align::Left, ink);
}

bool ColorPicker::reach_for(int x, int y, bool first)
{
    if (_options.layout != ColorLayout::Ring) {
        return reach_area(x, y, first);
    }
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    const float away = sqrtf(dx * dx + dy * dy), edge = hues() - static_cast<float>(ring()) / 2 - static_cast<float>(theme().px(12)) * less();
    float angle = atan2f(dx, -dy) * 180 / 3.14159265f;
    if (first) {
        _grip = away > edge ? 0 : away > edge - static_cast<float>(theme().px(62)) * less() ? 1 : -1;
        if (_grip == 1 && parts() > 2) {            // The arc on this side
            const float each = 360 / static_cast<float>(parts() - 1);
            _grip = 1 + LV_CLAMP(0, static_cast<int>(fmodf(angle + 180, 360) / each), parts() - 2);
        }
    }
    if (_grip < 0) {
        return false;
    }
    if (!can(part_at(_grip))) {
        return false;
    }
    if (!first) {                                   // It only came down there. A drag says so
        finger_has(static_cast<int>(part_at(_grip)));
    }
    if (_grip == 0) {
        put(What::Hue, static_cast<float>(lroundf(angle)));
        return true;
    }
    const float start = arc_start(_grip - 1), sweep = arc_sweep();
    angle -= start;
    const float before = parts() == 2 ? 45 : (360 - sweep) / 2;     // The end that is nearer
    while (angle < -before) {
        angle += 360;
    }
    while (angle >= 360 - before) {
        angle -= 360;
    }
    const int value = to_whole(LV_CLAMP(0.0f, angle / sweep, 1.0f) * 100);
    const What what = part_at(_grip);
    if (first || LV_ABS(value - value_of(what)) < 50) {
        put(what, static_cast<float>(value));
    }
    return true;
}

bool ColorPicker::reach_area(int x, int y, bool first)
{
    if (first) {
        _grip = -1;
        const int by = theme().metrics.tiny ? 1 : theme().px(8);
        for (int i = 0; i < parts(); i++) {
            _grip = area(part_at(i)).inset(-by).contains(x, y) ? i : _grip;
        }
    }
    if (_grip < 0) {
        return false;
    }
    const What what = part_at(_grip);
    const Box box = area(what);
    const bool both = is_square() && (what == What::Saturation || what == What::Third);
    if (!can(what) && !(both && (can(What::Saturation) || can(What::Third)))) {
        return false;
    }
    for (const What one : {What::Saturation, What::Third}) {
        if (!first && can(one) && (both || one == what)) {
            finger_has(static_cast<int>(one));
        }
    }
    if (!first && !both) {
        finger_has(static_cast<int>(what));
    }
    if (is_square() && (what == What::Saturation || what == What::Third)) {
        const float across = 100 * static_cast<float>(x - box.x) / static_cast<float>(LV_MAX(1, box.w)), up = 100 * static_cast<float>(box.bottom() - y) / static_cast<float>(LV_MAX(1, box.h));
        put(What::Saturation, can(What::Saturation) ? roundf(LV_CLAMP(0.0f, across, 100.0f)) : static_cast<float>(value_of(What::Saturation)), What::Third, can(What::Third) ? roundf(LV_CLAMP(0.0f, up, 100.0f)) : static_cast<float>(value_of(What::Third)));
    } else {
        put(what, roundf(band_share(theme(), box, x, y) * (what == What::Hue ? 359 : 100)));
    }
    return true;
}

bool ColorPicker::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grip = -2;                     // Not decided yet
        return false;
    }
    if (touch.phase != Touch::Drag || _grip == -1) {
        return false;
    }
    const Ref<ColorPicker> self(this);
    if (_grip == -2 && !reach_for(touch.x - touch.dx, touch.y - touch.dy, true)) {
        return false;
    }
    if (self && take_dial(0, true)) {
        _part = part_in(_grip);
        reach_for(touch.x, touch.y, false);
    }
    return true;
}

void ColorPicker::tapped(int x, int y)
{
    Component::tapped(x, y);
    const Ref<ColorPicker> self(this);
    if (has_dial() && reach_for(x, y, true) && self) {
        _part = part_in(_grip);
        invalidate();
    }
}

void ColorPicker::describe(std::vector<Affordance> &to) const
{
    for (int i = 0; i < parts(); i++) {
        const What what = part_at(i);
        Affordance one = about(Kind::Range);
        const std::string name = word_of(what);
        one.id += "-" + name_of(what);
        say_off(one, name_of(what));
        one.label = one.label.empty() ? heard_name(name_of(what), word(name)) : word("label_and_part", {{"label", one.label}, {"part", heard_name(name_of(what), word("part_" + name))}});
        one.value = static_cast<float>(value_of(what));
        one.max = what == What::Hue ? 359 : 100;
        one.unit = what == What::Hue ? "\xC2\xB0" : "%";
        to.push_back(std::move(one));
    }
}

Result ColorPicker::perform(const std::string &which, const Operation &operation)
{
    What what = What::Hue;
    std::vector<Affordance> own;
    describe(own);
    for (int i = 0; i < parts(); i++) {
        what = own[static_cast<size_t>(i)].id == which ? part_at(i) : what;
    }
    if (operation.op == Op::Set && !operation.option.empty() && !is_lamp()) {       // A whole colour, whichever part it is said to
        uint32_t rgba = 0;
        colour::Form form = colour::Form::Rgb;
        if (operation.option[0] != '#' || !colour::parse(operation.option, rgba, &form) || (colour::has_alpha(form) && _options.alpha < 0)) {
            return Result::BadArguments;
        }
        const uint32_t before = this->rgba();
        const Fine was = {_hue, _saturation, _third, _alpha};
        int values[4];
        for (int i = 0; i < parts(); i++) {
            values[i] = value_of(part_at(i));
        }
        set_rgba(rgba);
        for (int i = 0; i < parts(); i++) {
            if (!can(part_at(i)) && value_of(part_at(i)) != values[i]) {        // Not by way of all of them either
                _hue = was.hue, _saturation = was.saturation, _third = was.third, _alpha = was.alpha;
                changed();
                return Result::NoEffect;
            }
        }
        if (this->rgba() != before) {
            tell();
        }
        return Result::Done;
    }
    const float most = what == What::Hue ? 359 : 100;
    if (operation.op == Op::Set) {
        if (!operation.option.empty() || (!is_lamp() && (operation.value < 0 || operation.value > most))) {
            return Result::BadArguments;
        }
        put(what, static_cast<float>(lroundf(LV_CLAMP(0.0f, static_cast<float>(operation.value), most))));
    } else if (operation.op == Op::Nudge) {
        const int before = value_of(what), to = before + operation.delta % 36000;
        if ((what == What::Hue ? around(to, 360) : LV_CLAMP(0, to, 100)) == before) {
            return Result::NoEffect;
        }
        put(what, static_cast<float>(to));
    } else {
        return Result::Unsupported;
    }
    return Result::Done;
}

Ref<ColorPicker> color_picker(lv_obj_t *parent, ColorOptions options)
{
    return make_with<ColorPicker>(parent, std::move(options));
}

// --- Calendar -----------------------------------------------------------------------------------------------------

// The nearest one that there is
static Date a_day(Date date)
{
    date.month = LV_CLAMP(1, date.month, 12);
    date.day = LV_CLAMP(1, date.day, days_in(date.year, date.month));
    return date;
}

Calendar::Calendar(lv_obj_t *parent, CalendarOptions options) : Component(parent, id_or(options.id, options.label, "calendar"), options.label), _options(std::move(options))
{
    if (_options.months.size() != 12) {
        _options.months.clear();
    }
    if (_options.weekdays.size() != 7) {
        _options.weekdays.clear();
    }
    _options.first_weekday = around(_options.first_weekday, 7);
    _options.date = a_day(_options.date);
    set_touchable(true);
}

std::string Calendar::month_name(int month) const
{
    static const char *const names[] = {"january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december"};
    const auto at = static_cast<size_t>(month - 1);
    return _options.months.empty() ? word(names[at]) : _options.months[at];
}

std::string Calendar::weekday_name(int day) const
{
    static const char *const names[] = {"sunday_letter", "monday_letter", "tuesday_letter", "wednesday_letter", "thursday_letter", "friday_letter", "saturday_letter"};
    const auto at = static_cast<size_t>(day);
    return _options.weekdays.empty() ? word(names[at]) : _options.weekdays[at];
}

void Calendar::set(const Date &date)
{
    _options.date = a_day(date);
    invalidate();
    changed();
}

void Calendar::put(const Date &date)
{
    if (!(date == _options.date)) {
        _by_hand = true;
        set(date);
        _by_hand = false;
        call(_options.on_change, date);
    }
}

void Calendar::say_done()
{
    const Busy busy(*this);
    _begun.at(dates::text(_options.date));
    call(_options.on_done, _options.date);
}

void Calendar::gone_from()
{
    if (can_be_used() && _begun.other()) {
        say_done();
    }
}

void Calendar::turned(int steps)
{
    put(days_after(_options.date, steps));
}

void Calendar::month(int by)
{
    Date date = _options.date;
    const int months = date.year * 12 + date.month - 1 + by;
    date.year = months / 12;
    date.month = months % 12 + 1;
    date.day = LV_MIN(date.day, days_in(date.year, date.month));
    put(date);
}

static int calendar_head(const Theme &theme)
{
    return sizes::MONTH_HEAD.of(theme);
}

static int calendar_row(const Theme &theme)
{
    return sizes::DAY_HEIGHT.of(theme);
}

Extent Calendar::measure(int)
{
    const Theme &t = theme();
    const int column = sizes::DAY_WIDTH.of(t);
    return {7 * column, calendar_head(t) + sizes::WEEKDAYS.of(t) + 6 * calendar_row(t)};
}

void Calendar::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const Date &date = _options.date;
    const bool tiny = t.metrics.tiny;
    const int head = calendar_head(t), wide = column(), high = calendar_row(t), arrow = tiny ? 7 : t.icon(Size::Small);
    p.text(tiny ? t.fonts.small : t.fonts.text, word("month_and_year", {{"month", month_name(date.month)}, {"year", std::to_string(date.year)}}),
           {wide, 0, bounds().w - 2 * wide, head - t.px(8)}, Align::Center, colors.background.on);
    // On a round screen the corners are gone, so the arrows are nearer to the name
    const int in = tiny ? wide / 2 : wide * 9 / 10;
    p.icon(icons::chevron_left, in, (head - t.px(8)) / 2, arrow, readable(colors.muted, behind(), 3));
    p.icon(icons::chevron_right, bounds().w - in, (head - t.px(8)) / 2, arrow, readable(colors.muted, behind(), 3));
    int top = head;
    if (!tiny) {
        for (int i = 0; i < 7; i++) {
            p.text(t.fonts.small, weekday_name((i + _options.first_weekday) % 7), {i * wide, top - t.px(4), wide, t.px(24)}, Align::Center, readable(colors.muted, behind()));
        }
        top += sizes::WEEKDAYS.of(t);
    }
    const int before = around(weekday_of({date.year, date.month, 1}) - _options.first_weekday, 7);
    for (int day = 1; day <= days_in(date.year, date.month); day++) {
        const int at = before + day - 1, size = LV_MIN(wide, high) - (tiny ? 0 : t.px(2));
        const Box cell = {at % 7 * wide, top + at / 7 * high, wide, high};
        uint32_t ink = colors.background.on;
        if (day == date.day) {
            p.rect({cell.cx() - (tiny ? wide / 2 : size / 2), cell.cy() - size / 2, tiny ? wide : size, size}, t.control_radius(size), colors.primary.color);
            ink = readable(colors.primary.on, colors.primary.color);
        }
        p.text(t.fonts.small, std::to_string(day), cell, Align::Center, ink);
        if (!tiny && _options.marked && _options.marked({date.year, date.month, day})) {
            p.disc(cell.cx(), cell.bottom() - t.px(6), t.px(2), day == date.day ? ink : readable(colors.primary.color, behind(), 3));
        }
    }
}

bool Calendar::touch(const Touch &touch)
{
    if (touch.phase == Touch::Drag) {
        return LV_ABS(touch.dx) > LV_ABS(touch.dy);
    }
    if (touch.phase == Touch::Up && LV_ABS(touch.dx) > theme().px(40)) {
        month(touch.dx < 0 ? 1 : -1);
    }
    return false;
}

void Calendar::tapped(int x, int y)
{
    Component::tapped(x, y);
    if (!has_dial()) {
        return;
    }
    const int head = calendar_head(theme());
    if (y < head) {
        if (x < bounds().w / 3 || x > bounds().w * 2 / 3) {
            month(x < bounds().w / 3 ? -1 : 1);
        }
        return;
    }
    const int top = head + sizes::WEEKDAYS.of(theme());
    if (y >= top && x >= 0 && x < 7 * column()) {
        const Date &date = _options.date;
        const int before = around(weekday_of({date.year, date.month, 1}) - _options.first_weekday, 7);
        const int day = (y - top) / calendar_row(theme()) * 7 + x / column() - before + 1;
        if (day >= 1 && day <= days_in(date.year, date.month)) {
            put({date.year, date.month, day});
        }
    }
}

static std::string date_id(const Date &date)
{
    char text[40];
    snprintf(text, sizeof(text), "%04d-%02d-%02d", date.year, date.month, date.day);
    return text;
}

void Calendar::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    const Date &date = _options.date;
    if (one.label.empty()) {
        one.label = word("day");
    }
    one.total = days_in(date.year, date.month);
    for (int day = 1; day <= one.total; day++) {
        const Date each = {date.year, date.month, day};
        one.items.push_back({date_id(each), word("day_and_month", {{"day", std::to_string(day)}, {"month", month_name(date.month)}}), day == date.day});
    }
    one.focused = date.day - 1;
    to.push_back(std::move(one));
}

static constexpr int FAR_AWAY = 400000;     // Days. It counts by the month, and no one means a thousand years

Result Calendar::perform(const std::string &, const Operation &operation)
{
    const Date &date = _options.date;
    if (operation.op == Op::Move) {
        if (operation.delta > FAR_AWAY || operation.delta < -FAR_AWAY) {
            return Result::BadArguments;
        }
        turned(operation.delta);
        return Result::Done;
    }
    if (operation.op == Op::Focus) {
        if (operation.index < 0 || operation.index >= days_in(date.year, date.month)) {
            return Result::BadArguments;
        }
        put({date.year, date.month, operation.index + 1});
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int day = 1; day <= days_in(date.year, date.month) && !operation.option.empty(); day++) {
        if (date_id({date.year, date.month, day}) == operation.option) {
            const Ref<Calendar> self(this);
            const Date chosen = {date.year, date.month, day};
            put(chosen);
            if (self && _options.date == chosen) {            // Else it is what the app answered
                say_done();
            }
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;
}

Ref<Calendar> calendar(lv_obj_t *parent, CalendarOptions options)
{
    return make_with<Calendar>(parent, std::move(options));
}

} // namespace arx
