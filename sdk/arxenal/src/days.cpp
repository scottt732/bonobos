#include "../days.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static const char *const DAYS[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday"};
static const char *const MONTHS[] = {"january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december"};

static std::string two(int number)
{
    return (number < 10 ? "0" : "") + std::to_string(number);
}

// --- ClockFace ----------------------------------------------------------------------------------------------------

ClockFace::ClockFace(lv_obj_t *parent, ClockFaceOptions options) : Faced(parent, "clock", {}, options.label, {}, options.width, options.size), _options(std::move(options)), _known(clocks::parse(_options.time, _time))
{
}

bool ClockFace::set(const std::string &time)
{
    _known = clocks::parse(time, _time);
    resize();
    return _known;
}

std::string ClockFace::says() const
{
    if (!_known) {
        return {};
    }
    const std::string rest = ":" + two(_time.minute) + (_time.second < 0 ? "" : ":" + two(_time.second));
    return _options.twelve ? std::to_string(clocks::hour_of_twelve(_time.hour)) + rest + " " + word(_time.hour < 12 ? "am" : "pm") : two(_time.hour) + rest;
}

std::string ClockFace::caption() const
{
    return !_known ? sentence(word("not_known")) : std::string();
}

Extent ClockFace::face(int width) const
{
    if (!_options.digits) {
        return Faced::face(width);
    }
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int high = tiny ? t.fonts.small.cap + 3 : t.fonts.display.cap + t.px(12);
    const int wide = tiny ? text_width(t.fonts.small, _time.second < 0 ? "00:00" : "00:00:00") + (_options.twelve ? text_width(t.fonts.small, "AM") + 4 : 0) + 3 : text_width(t.fonts.display, _time.second < 0 ? "00:00" : "00:00:00") + (_options.twelve ? text_width(t.fonts.text, "AM") + t.px(20) : 0) + t.px(16);
    return {width == NATURAL ? wide : LV_MIN(width, wide), high};
}

void ClockFace::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    if (_options.digits) {
        const std::string all = says();
        const size_t space = all.find(' ');         // Before AM and PM, which stand small beside it
        paint_number(p, box, _known ? all.substr(0, space) : "--:--", _known && space != std::string::npos ? all.substr(space + 1) : "", _known ? ink() : muted());
        return;
    }
    const int radius = box.w / 2 - 1, cx = box.cx(), cy = box.cy();
    p.circle(cx, cy, radius, tiny ? 1 : t.px(3), bit ? 0xFFFFFF : readable(colors.outline, behind(), 2));
    const int out = radius - (tiny ? 2 : t.px(8));
    for (int i = 0; i < 60; i += tiny ? 15 : box.w < t.px(150) ? 5 : 1) {
        const float a = static_cast<float>(i) * 6;
        const bool hour = i % 5 == 0;
        const int in = out - (tiny ? 2 : t.px(i % 15 == 0 ? 18 : hour ? 12 : 5));
        p.line(circle_x(cx, static_cast<float>(out), a), circle_y(cy, static_cast<float>(out), a), circle_x(cx, static_cast<float>(in), a), circle_y(cy, static_cast<float>(in), a), tiny ? 1 : t.px(hour ? 4 : 2), hour ? muted() : bit ? 0xFFFFFF : readable(colors.outline, behind(), 2), false);
    }
    if (!_known) {
        return;
    }
    const clocks::Hands hands = clocks::hands_of(_time);
    const auto hand = [&](float angle, int percent, int back, int width, uint32_t color) {
        const float far = static_cast<float>(out * percent) / 100, behind_it = -static_cast<float>(out * back) / 100;
        p.line(circle_x(cx, behind_it, angle), circle_y(cy, behind_it, angle), circle_x(cx, far, angle), circle_y(cy, far, angle), width, color);
    };
    hand(hands.hour, 52, 0, tiny ? 3 : LV_MAX(3, box.w * 4 / 100), ink());
    hand(hands.minute, 80, 0, tiny ? 1 : LV_MAX(2, box.w * 25 / 1000), ink());
    const uint32_t accent = color_of(Tone::Primary);
    if (_time.second >= 0) {
        hand(hands.second, 88, 16, tiny ? 1 : LV_MAX(1, box.w / 100), accent);
    }
    p.disc(cx, cy, tiny ? 2 : LV_MAX(3, box.w * 3 / 100), accent);
}

Ref<ClockFace> clock(lv_obj_t *parent, ClockFaceOptions options)
{
    return make<ClockFace>(parent, std::move(options));
}

// --- Weekdays -----------------------------------------------------------------------------------------------------

Weekdays::Weekdays(lv_obj_t *parent, WeekdaysOptions options) : Component(parent, options.id.empty() && make_id(options.label).empty() ? "weekdays" : options.id, options.label), _options(std::move(options))
{
    _options.first_weekday = around(_options.first_weekday, 7);
    set_days(_options.days);
    set_width(_options.width);
    set_touchable(true);
}

std::vector<std::string> Weekdays::days() const
{
    std::vector<std::string> all;
    for (int i = 1; i <= 7; i++) {
        if (_on[static_cast<size_t>(i % 7)]) {
            all.push_back(DAYS[i % 7]);
        }
    }
    return all;
}

void Weekdays::set_days(const std::vector<std::string> &days)
{
    for (size_t i = 0; i < 7; i++) {
        _on[i] = std::find(days.begin(), days.end(), DAYS[i]) != days.end();
    }
    invalidate();
    changed();
}

bool Weekdays::can_use(int stop) const
{
    return !off(DAYS[day_at(stop)]);
}

void Weekdays::put(int day, bool on)
{
    bool &is = _on[static_cast<size_t>(day)];
    if (is != on) {
        is = on;
        invalidate();
        changed();
        call(_options.on_change, days());
    }
}

Extent Weekdays::measure(int width)
{
    const Theme &t = theme();
    width = width == NATURAL ? t.metrics.column() : width;
    const int each = width / 7;
    return {width, (label().empty() ? 0 : sizes::HEAD.of(t)) + (t.metrics.tiny ? 13 : LV_MIN(each, t.control(Size::Medium)))};
}

Box Weekdays::stop_box(int stop) const
{
    const Theme &t = theme();
    const int head = label().empty() ? 0 : sizes::HEAD.of(t), high = bounds().h - head, left = bounds().w * stop / 7, right = bounds().w * (stop + 1) / 7, gap = t.metrics.tiny ? 1 : t.px(3);
    const int wide = LV_MIN(right - left - 2 * gap, high);
    return {(left + right - wide) / 2, head + (high - wide) / 2, wide, wide};
}

std::optional<Component::PartMark> Weekdays::part_mark(const std::string &part) const
{
    for (int i = 0; i < 7; i++) {
        if (part == DAYS[day_at(i)]) {
            return mark_of(i);
        }
    }
    return {};
}

int Weekdays::stop_radius(int) const
{
    return theme().control_radius(stop_box(0).h);
}

void Weekdays::paint(Painter &p)
{
    const Theme &t = theme();
    p.text(t.body(), label(), {t.metrics.tiny ? 0 : t.px(4), 0, bounds().w, label().empty() ? 0 : sizes::HEAD.of(t)}, Align::Left, readable(t.colors().background.on, behind()));
    const Face &face = t.metrics.tiny || stop_box(0).w < t.px(38) ? t.fonts.small : t.fonts.text;
    for (int i = 0; i < 7; i++) {
        const int day = day_at(i);
        const bool on = _on[static_cast<size_t>(day)];
        uint8_t now = static_cast<uint8_t>(state() & DISABLED);
        now |= pressed_stop() == i && can_use(i) ? static_cast<uint8_t>(state() & PRESSED) : static_cast<uint8_t>(0);
        Look look = control_look(t, on ? Variant::Solid : t.skin.one_bit() ? Variant::Outline : Variant::Soft, on ? Tone::Primary : Tone::Neutral, now, behind());
        look.deep = false;
        paint_part(p, can_use(i), stop_box(i), [&] {
            const Box box = p.box(stop_box(i), stop_radius(0), look);
            p.text(face, letter_for(DAYS[day], word(std::string(DAYS[day]) + "_letter")), box, Align::Center, look.ink);
        });
    }
}

// Each of them is a part of the value, so each says what is new about it
void Weekdays::describe(std::vector<Affordance> &to) const
{
    for (int i = 0; i < 7; i++) {
        const int day = day_at(i);
        Affordance one = about(Kind::Toggle);
        one.id += std::string("-") + DAYS[day];
        one.label = label().empty() ? heard_name(DAYS[day], word(DAYS[day])) : word("label_and_part", {{"label", label()}, {"part", heard_name(DAYS[day], word(DAYS[day]))}});
        one.on = _on[static_cast<size_t>(day)];
        say_off(one, DAYS[day]);
        to.push_back(std::move(one));
    }
}

Result Weekdays::perform(const std::string &which, const Operation &operation)
{
    int day = 0;
    while (day < 6 && which != id() + "-" + DAYS[day]) {
        day++;
    }
    if (operation.op == Op::Flip) {
        if (!operation.on) {
            return Result::BadArguments;
        }
        put(day, *operation.on);
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || (operation.value != 0 && operation.value != 1)) {
        return Result::BadArguments;
    }
    put(day, operation.value == 1);
    return Result::Done;
}

Ref<Weekdays> weekdays(lv_obj_t *parent, WeekdaysOptions options)
{
    return make_with<Weekdays>(parent, std::move(options));
}

// --- DatePicker ---------------------------------------------------------------------------------------------------

DatePicker::DatePicker(lv_obj_t *parent, DatePickerOptions options) : Component(parent, options.id.empty() && make_id(options.label).empty() ? "date" : options.id, options.label), _options(std::move(options))
{
    Date start;
    if (!dates::parse(_options.value, _options.order, start)) {
        dates::parse(_options.today, _options.order, start);
    }
    if (!dates::parse(_options.first, _options.order, _first)) {
        _first = {LV_MAX(1, start.year - 100), 1, 1};
    }
    if (!dates::parse(_options.last, _options.order, _last)) {
        _last = {LV_MIN(dates::LAST_YEAR, start.year + 100), 12, 31};
    }
    _last = _last < _first ? _first : _last;
    _date.first_year = _first.year, _date.last_year = _last.year;
    _date.set(start < _first ? _first : _last < start ? _last : start);
    set_width(_options.width);
}

bool DatePicker::set_value(const std::string &text)
{
    Date date;
    if (!dates::parse(text, _options.order, date) || date < _first || _last < date) {
        return false;
    }
    if (date != _date.is) {                             // The same again changes nothing, not even which day was wanted
        _date.set(date);
        show();
    }
    return true;
}

std::string DatePicker::label_of(char part) const
{
    const std::string what = word(part == 'd' ? "part_day" : part == 'm' ? "part_month" : "part_year");
    return label().empty() ? sentence(what) : word("label_and_part", {{"label", label()}, {"part", what}});
}

void DatePicker::parts_renamed()
{
    for (size_t i = 0; i < 3; i++) {
        if (_wheels[i]) {
            _wheels[i]->set_label(label_of(dates::parts_of(_options.order)[i]));
        }
    }
}

Ref<Wheel> DatePicker::wheel_for(char part)
{
    const char *name = part == 'd' ? "-day" : part == 'm' ? "-month" : "-year";
    WheelOptions options;
    options.label = label_of(part);
    options.id = id() + name;
    options.count = part == 'd' ? days_in(_date.is.year, _date.is.month) : part == 'm' ? 12 : _last.year - _first.year + 1;
    options.item = [this, part](int i) { return part == 'm' && _names ? word(MONTHS[i]) : std::to_string(least(part) + i); };
    for (int i = 0; part == 'm' && i < 12; i++) {       // Not from its name, as that is another one in each language
        options.ids.push_back(std::to_string(i + 1));
    }
    options.chosen = _date.value(part) - least(part);
    options.rows = _options.rows;
    options.loops = part != 'y';
    options.width = 1;                                  // measure() says it
    options.on_change = [this, part](int i) { turned_to(part, least(part) + i); };
    const Ref<Wheel> one = wheel(obj(), std::move(options));
    one->without_time();
    return one;
}

void DatePicker::restyled()
{
    if (!_wheels[0]) {
        show_overflow(obj());
        for (size_t i = 0; i < 3; i++) {
            _wheels[i] = wheel_for(dates::parts_of(_options.order)[i]);
        }
        enabled_changed();
    }
}

void DatePicker::enabled_changed()
{
    for (const Ref<Wheel> &one : _wheels) {
        if (one) {
            one->set_enabled(enabled(), why_disabled());
        }
    }
}

void DatePicker::turned_to(char part, int value)
{
    if (_showing) {
        return;
    }
    const Date before = _date.is;
    _date.turn(part, value - _date.value(part));
    if (_date.is < _first || _last < _date.is) {        // Without forgetting the day that was wanted
        const int wanted = _date.wanted;
        _date.set(_date.is < _first ? _first : _last);
        _date.wanted = part == 'd' ? _date.wanted : wanted;
    }
    _by_hand = true;
    show();
    _by_hand = false;
    if (_date.is != before) {
        call(_options.on_change, this->value());
    }
}

void DatePicker::gone_from()
{
    if (can_be_used() && _begun.other()) {
        const Busy busy(*this);
        _begun.at(value());
        call(_options.on_done, value());
    }
}

void DatePicker::show()
{
    _showing = true;
    for (size_t i = 0; i < 3; i++) {
        const char part = dates::parts_of(_options.order)[i];
        if (!_wheels[i]) {
            continue;
        }
        const int to = _date.value(part) - least(part);
        if (part == 'd') {                              // First where it is, so that it is still there when there are fewer
            _wheels[i]->choose(to);
            _wheels[i]->set_count(days_in(_date.is.year, _date.is.month));
        }
        _wheels[i]->choose(to);
    }
    _showing = false;
    changed();
}

int DatePicker::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme()) + (theme().metrics.tiny ? 0 : theme().px(10));       // The mark around a wheel needs some
}

Extent DatePicker::measure(int width)
{
    const Theme &t = theme();
    width = width == NATURAL ? t.metrics.column() : width;
    const int head = this->head(), gap = t.metrics.tiny ? 2 : t.px(8), room = width - 2 * gap, months = room * 57 / 100;
    _names = !t.metrics.tiny;                           // Of the months, if there is room for all of them. Otherwise their numbers
    for (int i = 0; i < 12; i++) {
        _names = _names && text_width(t.fonts.title, word(MONTHS[i])) <= months;
    }
    int left = 0;
    for (size_t i = 0; i < 3; i++) {
        const char part = dates::parts_of(_options.order)[i];
        const int wide = t.metrics.tiny ? room / 3 : part == 'm' ? months : room * (part == 'd' ? 17 : 26) / 100;
        if (_wheels[i] && _wheels[i]->obj()) {
            _wheels[i]->set_width(wide);
            lv_obj_set_pos(_wheels[i]->obj(), left, head);
        }
        left += wide + gap;
    }
    return {width, head + _options.rows * wheel_pitch(t)};
}

void DatePicker::paint(Painter &p)
{
    const Theme &t = theme();
    p.text(t.body(), label(), {t.metrics.tiny ? 0 : t.px(4), 0, bounds().w, label().empty() ? 0 : sizes::HEAD.of(t)}, Align::Left, readable(t.colors().background.on, behind()));
}

// The wheels say what they are on, and this one all that is said of the value: `changed`, `now`, and why it is disabled
void DatePicker::describe(std::vector<Affordance> &to) const
{
    Affordance whole = about(Kind::Action);
    whole.label = word("label_and_value", {{"label", label().empty() ? word("date") : label()}, {"value", value()}});
    to.push_back(std::move(whole));
}

Result DatePicker::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Set && operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    if (operation.op == Op::Invoke && operation.option.empty()) {
        stage()->turn_to(_wheels[0].get(), 0);
        return Result::Done;
    }
    const std::string before = value();
    if (!set_value(operation.option)) {
        return Result::BadArguments;
    }
    const Ref<DatePicker> self(this);
    const std::string said = value();
    if (said != before) {
        call(_options.on_change, said);
    }
    if (self && value() == said) {              // Else it is what the app answered
        _begun.at(value());
        call(_options.on_done, value());
    }
    return Result::Done;
}

Ref<DatePicker> date_picker(lv_obj_t *parent, DatePickerOptions options)
{
    return make_with<DatePicker>(parent, std::move(options));
}

} // namespace arx
