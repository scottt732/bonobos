#include "../pickers.hpp"

#include <cmath>
#include <cstdio>

namespace kit {

// These may well have no label. Then what they are is their id.
static std::string id_or(const std::string &id, const std::string &label, const char *what)
{
    return id.empty() && label.empty() ? what : id;
}

// --- Keypad -------------------------------------------------------------------------------------------------------

Keypad::Keypad(lv_obj_t *parent, KeypadOptions options) : Component(parent, id_or(options.id, options.label, "keypad"), options.label), _options(std::move(options)), _shake(*this, 0)
{
    set_touchable(true);
}

std::string Keypad::key_of(int place)
{
    return place < 9 ? std::to_string(place + 1) : place == 9 ? "done" : place == 10 ? "0" : "delete";
}

static int key_size(const Theme &theme)
{
    return theme.metrics.tiny ? 11 : theme.px(68);
}

static int key_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : theme.px(10);
}

static int keypad_head(const Theme &theme)
{
    return theme.metrics.tiny ? 9 : theme.px(66);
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
    _entered.clear();
    invalidate();
}

void Keypad::wrong()
{
    _entered.clear();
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
        const std::string all = _entered;
        const Ref<Keypad> self(this);
        call(_options.on_done, all);
        if (self && _entered == all) {
            clear();
        }
    }
}

void Keypad::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const int moved = static_cast<int>(lroundf(sinf(_shake.now() * 6 * 3.14159f) * _shake.now() * static_cast<float>(t.px(16))));
    const int cx = bounds().w / 2 + moved, cy = tiny ? 4 : t.px(20);
    if (_entered.empty() && !label().empty() && !_wrong) {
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
        one.label = "Keypad";
    }
    for (int i = 0; i < stops(); i++) {
        const std::string key = key_of(place_of(i));
        one.items.push_back({key, key == "done" ? "Done" : key == "delete" ? "Delete" : key});
    }
    one.total = stops();
    one.focused = focused_stop();
    to.push_back(std::move(one));
}

Result Keypad::perform(const std::string &, const Operation &operation)
{
    const int now = LV_MAX(0, focused_stop());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = operation.op == Op::Focus ? operation.index : LV_CLAMP(0, now + operation.delta, stops() - 1);
        if (to < 0 || to >= stops()) {
            return Result::BadArguments;
        }
        stage()->turn_to(this, to);
        changed();
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int i = 0; i < stops(); i++) {
        if (operation.option.empty() ? i == now : key_of(place_of(i)) == operation.option) {
            activate(i);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

Ref<Keypad> keypad(lv_obj_t *parent, KeypadOptions options)
{
    return make<Keypad>(parent, std::move(options));
}

// --- TimePicker ---------------------------------------------------------------------------------------------------

TimePicker::TimePicker(lv_obj_t *parent, TimeOptions options)
    : Component(parent, id_or(options.id, options.label, "time"), options.label), _options(std::move(options)), _hour(around(_options.hour, 24)), _minute(0), _hours_at(*this, 0), _minutes_at(*this, 0)
{
    _options.step = LV_CLAMP(1, _options.step, 30);
    _minute = around(_options.minute, 60) / _options.step;
    _hours_at.jump(static_cast<float>(_hour));
    _minutes_at.jump(static_cast<float>(_minute));
    set_touchable(true);
}

int TimePicker::hour() const
{
    return _hour;
}

int TimePicker::minute() const
{
    return _minute * _options.step;
}

void TimePicker::set(int hour, int minute)
{
    _hour = around(hour, 24);
    _minute = around(minute, 60) / _options.step;
    _hours_at.jump(static_cast<float>(_hour));
    _minutes_at.jump(static_cast<float>(_minute));
    changed();
}

void TimePicker::put(bool minutes, float at)
{
    (minutes ? _minutes_at : _hours_at).go(at, theme().normal());
    const int value = around(static_cast<int>(lroundf(at)), minutes ? 60 / _options.step : 24);
    int &mine = minutes ? _minute : _hour;
    if (value != mine) {
        mine = value;
        changed();
        call(_options.on_change, hour(), minute());
    }
}

void TimePicker::turned(int steps)
{
    put(_minutes, roundf((_minutes ? _minutes_at : _hours_at).target()) + static_cast<float>(steps));
}

bool TimePicker::next_part()
{
    _minutes = !_minutes;
    return _minutes;
}

Extent TimePicker::measure(int)
{
    const Theme &t = theme();
    const int each = text_width(t.fonts.title, "00") + (t.metrics.tiny ? 8 : t.px(52));
    return {2 * each + (t.metrics.tiny ? 6 : t.px(18)) + (_options.twelve ? text_width(t.fonts.small, "PM") + (t.metrics.tiny ? 4 : t.px(28)) : 0), 3 * wheel_pitch(t)};
}

Box TimePicker::column(bool minutes) const
{
    const int each = text_width(theme().fonts.title, "00") + (theme().metrics.tiny ? 8 : theme().px(52)), gap = theme().metrics.tiny ? 6 : theme().px(18);
    return {minutes ? each + gap : 0, 0, each, bounds().h};
}

void TimePicker::paint(Painter &p)
{
    const Theme &t = theme();
    const int high = wheel_pitch(t), middle = bounds().cy();
    const auto two = [](int value) { return (value < 10 ? "0" : "") + std::to_string(value); };
    for (const bool minutes : {false, true}) {
        const Box box = column(minutes), window = {box.x, middle - high / 2, box.w, high};
        paint_window(p, window, behind());
        if (held() && minutes == _minutes) {
            p.frame(window, LV_MIN(t.control_radius(high), t.px(24)), t.colors().focus, t.metrics.tiny ? 1 : t.px(3));
        }
        const auto item = [&](int i) { return minutes ? two(i * _options.step) : _options.twelve ? std::to_string(around(i + 11, 12) + 1) : two(i); };
        paint_wheel(p, box, (minutes ? _minutes_at : _hours_at).now(), minutes ? 60 / _options.step : 24, true, item, Align::Center, behind());
    }
    const int dot = t.metrics.tiny ? 1 : t.px(4), x = (column(false).right() + column(true).x) / 2;
    for (const int off : {-1, 1}) {
        p.disc(x, middle + off * t.fonts.title.cap / 3, dot, t.colors().background.on);
    }
    if (_options.twelve) {
        const int left = column(true).right();
        p.text(t.fonts.small, _hour < 12 ? "AM" : "PM", {left, 0, bounds().w - left, bounds().h}, Align::Right, readable(t.colors().muted, behind()));
    }
}

bool TimePicker::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        const bool minutes = touch.x >= column(true).x - theme().px(9);
        _fling.down((minutes ? _minutes_at : _hours_at).now());
    } else if (touch.phase == Touch::Drag && (held() || LV_ABS(touch.dy) >= LV_ABS(touch.dx))) {
        const bool minutes = touch.x - touch.dx >= column(true).x - theme().px(9);
        stage()->focus(this, 0, true);
        _minutes = minutes;
        const int count = minutes ? 60 / _options.step : 24;
        (minutes ? _minutes_at : _hours_at).jump(_fling.drag(touch.dy, wheel_pitch(theme()), count, true));
        return true;
    } else if (touch.phase == Touch::Up) {
        put(_minutes, _fling.up(0, true));
    }
    return false;
}

void TimePicker::tapped(int x, int y)
{
    Component::tapped(x, y);
    if (!enabled()) {
        return;
    }
    _minutes = x >= column(true).x - theme().px(9);
    invalidate();
    const int rows = static_cast<int>(lroundf(static_cast<float>(y - bounds().cy()) / static_cast<float>(wheel_pitch(theme()))));
    if (rows) {
        turned(rows);
    }
}

void TimePicker::describe(std::vector<Affordance> &to) const
{
    for (const bool minutes : {false, true}) {
        Affordance one = about(Kind::Range);
        one.id += minutes ? "-minute" : "-hour";
        one.label += one.label.empty() ? (minutes ? "Minutes" : "Hours") : (minutes ? ", minutes" : ", hours");
        one.value = static_cast<float>(minutes ? minute() : hour());
        one.max = static_cast<float>(minutes ? 60 - _options.step : 23);
        one.step = static_cast<float>(minutes ? _options.step : 1);
        to.push_back(std::move(one));
    }
}

Result TimePicker::perform(const std::string &which, const Operation &operation)
{
    const bool minutes = which == id() + "-minute";
    const Tween &at = minutes ? _minutes_at : _hours_at;
    if (operation.op == Op::Nudge) {
        put(minutes, roundf(at.target()) + static_cast<float>(operation.delta));
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!(operation.value >= 0 && operation.value < (minutes ? 60 : 24))) {
        return Result::BadArguments;
    }
    put(minutes, floorf(operation.value / static_cast<float>(minutes ? _options.step : 1)));
    return Result::Done;
}

Ref<TimePicker> time_picker(lv_obj_t *parent, TimeOptions options)
{
    return make<TimePicker>(parent, std::move(options));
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
    set(_options.hue, _options.light);
    set_touchable(true);
}

void ColorPicker::set(int hue, int light)
{
    _options.hue = around(hue, 360);
    _options.light = LV_CLAMP(0, light, 100);
    invalidate();
    changed();
}

void ColorPicker::put(bool light, int value)
{
    value = light ? LV_CLAMP(0, value, 100) : around(value, 360);
    if (value != (light ? _options.light : _options.hue)) {
        const int before = light ? _options.light : _options.hue;
        (light ? _options.light : _options.hue) = value;
        const int middle = bounds().w / 2, inner = middle - ring();
        if (theme().metrics.tiny) {
            invalidate();
        } else {        // The ring itself stays as it is
            if (!light && LV_ABS(value - before) < 180) {
                invalidate(arc_box(middle, middle, middle - 2 - ring() / 2, static_cast<float>(before), static_cast<float>(value), ring()));
            } else if (!light) {
                invalidate();
            }
            invalidate({middle - inner, middle - inner, 2 * inner, 2 * inner});
        }
        changed();
        call(_options.on_change, color());
    }
}

void ColorPicker::turned(int steps)
{
    put(_lights, (_lights ? _options.light : _options.hue) + steps * (_lights ? 2 : 4));
}

bool ColorPicker::next_part()
{
    _lights = !_lights;
    return _lights;
}

Extent ColorPicker::measure(int)
{
    const Metrics &m = theme().metrics;
    const int size = _options.size ? _options.size : LV_MIN(m.width, m.height) - (m.tiny ? 2 : 2 * theme().px(30));
    return {size, size};
}

int ColorPicker::ring() const
{
    return theme().metrics.tiny ? 5 : bounds().w / 11;
}

void ColorPicker::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int size = bounds().w, middle = size / 2, wide = ring(), radius = middle - 2, thumb = tiny ? 3 : wide * 62 / 100;
    constexpr int EACH = 6;
    for (int from = 0; from < 360; from += EACH) {
        if (t.skin.one_bit()) {
            const bool long_one = from % 30 == 0;
            p.line(circle_x(middle, static_cast<float>(radius), static_cast<float>(from)), circle_y(middle, static_cast<float>(radius), static_cast<float>(from)),
                   circle_x(middle, static_cast<float>(radius - wide / (long_one ? 1 : 2)), static_cast<float>(from)),
                   circle_y(middle, static_cast<float>(radius - wide / (long_one ? 1 : 2)), static_cast<float>(from)), tiny ? 1 : t.px(long_one ? 4 : 2), 0xFFFFFF, false);
        } else {
            // A little further than its own part, so that no gap shows between two
            p.arc(middle, middle, radius, wide, static_cast<float>(from), static_cast<float>(from + EACH) + 0.7f, color_of(from + EACH / 2, 50), false);
        }
    }
    const uint32_t now = color(), on = t.skin.one_bit() ? 0xFFFFFF : now;
    const auto handle = [&](float angle, int from_middle, uint32_t fill, bool active) {
        const int x = circle_x(middle, static_cast<float>(from_middle), angle), y = circle_y(middle, static_cast<float>(from_middle), angle);
        p.disc(x, y, thumb + (tiny ? 1 : t.px(5)), t.skin.one_bit() ? 0 : 0x101010);
        p.disc(x, y, thumb + (tiny ? 0 : t.px(3)), 0xFFFFFF);
        if (!t.skin.one_bit()) {
            p.disc(x, y, thumb - t.px(1), fill);
        }
        if (active && held()) {
            p.circle(x, y, thumb + (tiny ? 2 : t.px(9)), tiny ? 1 : t.px(3), t.colors().focus);
        }
    };
    handle(static_cast<float>(_options.hue), radius - wide / 2, color_of(_options.hue, 50), !_lights);
    if (tiny) {
        p.text(t.fonts.small, std::to_string(_lights ? _options.light : _options.hue), bounds(), Align::Center, 0xFFFFFF);
        return;
    }
    // How light it is, from black over the colour to white
    const int inner = radius - wide - t.px(28), thin = t.px(12);
    constexpr int PARTS = 18;
    for (int i = 0; i < PARTS; i++) {
        const float from = LIGHT_START + LIGHT_SWEEP * static_cast<float>(i) / PARTS, to = LIGHT_START + LIGHT_SWEEP * static_cast<float>(i + 1) / PARTS;
        if (t.skin.one_bit()) {
            p.arc(middle, middle, inner, LV_MAX(1, thin * (i + 1) / PARTS), from, to, 0xFFFFFF, false);
        } else {
            p.arc(middle, middle, inner, thin, from, to + (i + 1 < PARTS ? 0.8f : 0), color_of(_options.hue, 100 * (2 * i + 1) / (2 * PARTS)), false);
        }
    }
    handle(LIGHT_START + LIGHT_SWEEP * static_cast<float>(_options.light) / 100, inner - thin / 2, now, _lights);
    const int core = inner - thin - t.px(40);
    if (t.skin.one_bit()) {
        p.text(t.fonts.title, std::to_string(_options.hue) + "\xC2\xB0", bounds(), Align::Center, 0xFFFFFF);
    } else {
        p.disc(middle, middle, core, on);
        p.circle(middle, middle, core, LV_MAX(1, t.px(2)), mix(behind(), t.colors().outline, 70));
        if (!label().empty()) {
            p.text(t.fonts.text, label(), {middle - core * 8 / 10, 0, core * 16 / 10, size}, Align::Center, readable(contrast(now, 0xFFFFFF) > 3 ? 0xFFFFFF : 0x000000, now));
        }
    }
}

bool ColorPicker::reach_for(int x, int y, bool first)
{
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    const float away = sqrtf(dx * dx + dy * dy), edge = middle - static_cast<float>(ring()) - static_cast<float>(theme().px(12));
    if (first) {
        _grip = away > edge ? 0 : away > edge - static_cast<float>(theme().px(62)) ? 1 : -1;
    }
    if (_grip < 0) {
        return false;
    }
    float angle = atan2f(dx, -dy) * 180 / 3.14159265f;
    if (_grip == 0) {
        put(false, static_cast<int>(lroundf(angle)));
        return true;
    }
    angle -= LIGHT_START;
    while (angle < -45) {
        angle += 360;
    }
    const int light = static_cast<int>(lroundf(LV_CLAMP(0.0f, angle / LIGHT_SWEEP, 1.0f) * 100));
    if (first || LV_ABS(light - _options.light) < 50) {
        put(true, light);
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
    if (self) {
        stage()->focus(this, 0, true);
        _lights = _grip == 1;
        reach_for(touch.x, touch.y, false);
    }
    return true;
}

void ColorPicker::tapped(int x, int y)
{
    Component::tapped(x, y);
    const Ref<ColorPicker> self(this);
    if (enabled() && reach_for(x, y, true) && self) {
        _lights = _grip == 1;
        invalidate();
    }
}

void ColorPicker::describe(std::vector<Affordance> &to) const
{
    for (const bool light : {false, true}) {
        Affordance one = about(Kind::Range);
        one.id += light ? "-light" : "-hue";
        one.label += one.label.empty() ? (light ? "Lightness" : "Hue") : (light ? ", lightness" : ", hue");
        one.value = static_cast<float>(light ? _options.light : _options.hue);
        one.max = light ? 100 : 359;
        one.unit = light ? "%" : "\xC2\xB0";
        to.push_back(std::move(one));
    }
}

Result ColorPicker::perform(const std::string &which, const Operation &operation)
{
    const bool light = which == id() + "-light";
    if (operation.op == Op::Set) {
        if (!std::isfinite(operation.value)) {
            return Result::BadArguments;
        }
        put(light, static_cast<int>(lroundf(LV_CLAMP(0.0f, operation.value, light ? 100.0f : 359.0f))));
    } else if (operation.op == Op::Nudge) {
        put(light, (light ? _options.light : _options.hue) + operation.delta);
    } else {
        return Result::Unsupported;
    }
    return Result::Done;
}

Ref<ColorPicker> color_picker(lv_obj_t *parent, ColorOptions options)
{
    return make<ColorPicker>(parent, std::move(options));
}

// --- Calendar -----------------------------------------------------------------------------------------------------

int days_in(int year, int month)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return days[around(month - 1, 12)] + (month == 2 && leap ? 1 : 0);
}

int weekday_of(const Date &date)
{
    int days = date.day;
    for (int month = 1; month < date.month; month++) {
        days += days_in(date.year, month);
    }
    const int before = date.year - 1;
    return around(before + before / 4 - before / 100 + before / 400 + days, 7);
}

Date days_after(Date date, int days)
{
    date.day += days;
    while (date.day < 1) {
        if (--date.month < 1) {
            date.month = 12;
            date.year--;
        }
        date.day += days_in(date.year, date.month);
    }
    while (date.day > days_in(date.year, date.month)) {
        date.day -= days_in(date.year, date.month);
        if (++date.month > 12) {
            date.month = 1;
            date.year++;
        }
    }
    return date;
}

Calendar::Calendar(lv_obj_t *parent, CalendarOptions options) : Component(parent, id_or(options.id, options.label, "calendar"), options.label), _options(std::move(options))
{
    if (_options.months.size() != 12) {
        _options.months = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    }
    if (_options.weekdays.size() != 7) {
        _options.weekdays = {"S", "M", "T", "W", "T", "F", "S"};
    }
    set_touchable(true);
}

void Calendar::set(const Date &date)
{
    _options.date = date;
    invalidate();
    changed();
}

void Calendar::put(const Date &date)
{
    if (!(date == _options.date)) {
        set(date);
        call(_options.on_change, date);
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
    return theme.metrics.tiny ? 9 : theme.px(46);
}

static int calendar_row(const Theme &theme)
{
    return theme.metrics.tiny ? 9 : theme.px(41);
}

Extent Calendar::measure(int)
{
    const Theme &t = theme();
    const int column = t.metrics.tiny ? 17 : t.px(47);
    return {7 * column, calendar_head(t) + (t.metrics.tiny ? 0 : t.px(28)) + 6 * calendar_row(t)};
}

void Calendar::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const Date &date = _options.date;
    const bool tiny = t.metrics.tiny;
    const int head = calendar_head(t), wide = column(), high = calendar_row(t), arrow = tiny ? 7 : t.icon(Size::Small);
    p.text(tiny ? t.fonts.small : t.fonts.text, _options.months[static_cast<size_t>(date.month - 1)] + " " + std::to_string(date.year),
           {wide, 0, bounds().w - 2 * wide, head - t.px(8)}, Align::Center, colors.background.on);
    // On a round screen the corners are gone, so the arrows are nearer to the name
    const int in = tiny ? wide / 2 : wide * 9 / 10;
    p.icon(icons::chevron_left, in, (head - t.px(8)) / 2, arrow, readable(colors.muted, behind(), 3));
    p.icon(icons::chevron_right, bounds().w - in, (head - t.px(8)) / 2, arrow, readable(colors.muted, behind(), 3));
    int top = head;
    if (!tiny) {
        for (int i = 0; i < 7; i++) {
            p.text(t.fonts.small, _options.weekdays[static_cast<size_t>((i + _options.first_weekday) % 7)], {i * wide, top - t.px(4), wide, t.px(24)}, Align::Center, readable(colors.muted, behind()));
        }
        top += t.px(28);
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
    if (!enabled()) {
        return;
    }
    const int head = calendar_head(theme());
    if (y < head) {
        if (x < bounds().w / 3 || x > bounds().w * 2 / 3) {
            month(x < bounds().w / 3 ? -1 : 1);
        }
        return;
    }
    const int top = head + (theme().metrics.tiny ? 0 : theme().px(28));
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
        one.label = "Day";
    }
    one.total = days_in(date.year, date.month);
    for (int day = 1; day <= one.total; day++) {
        const Date each = {date.year, date.month, day};
        one.items.push_back({date_id(each), std::to_string(day) + " " + _options.months[static_cast<size_t>(date.month - 1)], day == date.day});
    }
    one.focused = date.day - 1;
    to.push_back(std::move(one));
}

Result Calendar::perform(const std::string &, const Operation &operation)
{
    const Date &date = _options.date;
    if (operation.op == Op::Move) {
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
            put({date.year, date.month, day});
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;
}

Ref<Calendar> calendar(lv_obj_t *parent, CalendarOptions options)
{
    return make<Calendar>(parent, std::move(options));
}

} // namespace kit
