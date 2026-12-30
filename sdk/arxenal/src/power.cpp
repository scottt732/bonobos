#include "../power.hpp"
#include "../orient.hpp"
#include "../sizes.hpp"

#include <cmath>

namespace arx {

// --- Battery ------------------------------------------------------------------------------------------------------

std::vector<Zone> battery_zones()
{
    return {{0, 11, "battery_empty", Tone::Danger}, {11, 21, "battery_low", Tone::Warning}, {21, 101, "", Tone::Success}};
}

Battery::Battery(lv_obj_t *parent, BatteryOptions options) : Measured(parent, "battery", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.level)
{
}

void Battery::set(Maybe level, bool charging, std::optional<int> left)
{
    _options.level = level, _options.charging = charging, _options.left = left;
    _at.go(level, theme().normal());
    resize();
}

std::string Battery::value_text() const
{
    return _options.level ? number_text(measures::rounded(LV_CLAMP(0.0f, *_options.level, 100.0f), 1), 1, "%") : std::string();
}

std::string Battery::note() const
{
    return sentence(joined({zone() ? zone_words(*zone()) : std::string(), _options.charging ? word("charging") : std::string()}));
}

// Hours and minutes, or minutes, or seconds
static std::string length_words(int seconds)
{
    const int minutes = (seconds + 30) / 60, hours = minutes / 60;
    if (seconds < 60) {
        return word("n_seconds", {{"n", std::to_string(LV_MAX(0, seconds))}});
    }
    return joined({hours ? word("n_hours", {{"n", std::to_string(hours)}}) : std::string(), minutes % 60 ? word("n_minutes", {{"n", std::to_string(minutes % 60)}}) : std::string()});
}

std::string Battery::aside() const
{
    return _options.left ? word(_options.charging ? "time_to_full" : "time_left", {{"time", length_words(*_options.left)}}) : std::string();
}

std::string Battery::says() const
{
    const std::string rest = joined({_options.charging ? word("charging") : std::string(), aside()});
    if (!_options.level) {
        return rest.empty() ? rest : joined({word("not_known"), rest});
    }
    return joined({value_text(), zone() ? zone_words(*zone()) : std::string(), rest});
}

void Battery::paint_picture(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int line = tiny ? 1 : t.px(4), high = box.h - (tiny ? 2 : t.px(8)), pole = tiny ? 2 : t.px(8), y = box.y + (box.h - high) / 2;
    const Box can = {box.x, y, box.w - pole - (tiny ? 1 : t.px(3)), high};
    const int radius = LV_MIN(t.control_radius(high), tiny ? 2 : t.px(16));
    const uint32_t edge = bit ? 0xFFFFFF : readable(t.colors().outline, behind(), 2);
    p.frame(can, radius, edge, line);
    p.rect({box.right() - pole, box.cy() - high / 5, pole, high * 2 / 5}, tiny ? 0 : t.px(3), edge);
    const Box in = can.inset(2 * line);
    const float share = LV_CLAMP(0.0f, _at.now() / 100, 1.0f);
    const uint32_t color = color_of(_options.charging ? Tone::Primary : zone() ? zone()->tone : Tone::Primary);
    const int full = _at.known() && share > 0 ? LV_MAX(tiny ? 1 : t.px(6), to_whole(share * static_cast<float>(in.w))) : 0;
    if (full) {
        p.rect({in.x, in.y, full, in.h}, LV_MIN(LV_MAX(0, radius - line), LV_MIN(full, in.h) / 2), color);
    }
    if (_options.charging) {                            // On what it covers, a bolt that can be seen on both
        const int size = tiny ? 9 : t.icon(Size::Medium), half = size / 2 + (tiny ? 0 : t.px(5));
        p.disc(in.cx(), in.cy(), half, bit ? 0 : behind());
        p.icon(icons::bolt, in.cx(), in.cy(), size, color, 1.2f);
    }
}

Ref<Battery> battery(lv_obj_t *parent, BatteryOptions options)
{
    return make<Battery>(parent, std::move(options));
}

// --- PowerMeter ---------------------------------------------------------------------------------------------------

PowerMeter::PowerMeter(lv_obj_t *parent, PowerMeterOptions options) : Sensed(parent, "power-meter", options.id, options.label, options.age, options.width), _options(std::move(options))
{
    tell("-reset", "reset", false, _options.on_reset);
}

void PowerMeter::set(Maybe voltage, Maybe current, Maybe power, Maybe energy)
{
    _options.voltage = voltage, _options.current = current, _options.power = power, _options.energy = energy;
    resize();
}

std::vector<PowerMeter::Cell> PowerMeter::cells() const
{
    std::vector<PowerPart> shows = _options.shows;
    if (shows.empty()) {
        shows = {PowerPart::Voltage, PowerPart::Current, PowerPart::Power};
        if (_options.energy) {
            shows.push_back(PowerPart::Energy);
        }
    }
    std::vector<Cell> all;
    for (const PowerPart one : shows) {
        if (one == PowerPart::Energy) {
            const Unit &unit = measures::unit_at(Quantity::Energy, static_cast<int>(_options.unit));
            all.push_back({"energy", _options.energy ? number_text(measures::rounded(measures::shown(*_options.energy, unit), unit.step), unit.step) : std::string(), unit.label});
        } else {
            const Maybe &value = one == PowerPart::Voltage ? _options.voltage : one == PowerPart::Current ? _options.current : _options.power;
            const float step = one == PowerPart::Power ? 0.1f : 0.01f;
            all.push_back({one == PowerPart::Voltage ? "voltage" : one == PowerPart::Current ? "current" : "power", value ? number_text(measures::rounded(*value, step), step) : std::string(), one == PowerPart::Voltage ? "V" : one == PowerPart::Current ? "A" : "W"});
        }
    }
    return all;
}

std::string PowerMeter::says() const
{
    std::vector<std::string> all;
    bool any = false;
    for (const Cell &one : cells()) {
        any = any || !one.number.empty();
        all.push_back(word("name_and_value", {{"name", word(one.name)}, {"value", one.number.empty() ? word("not_known") : one.number + unit_after(one.unit)}}));
    }
    return any ? joined(all) : std::string();
}

int PowerMeter::columns() const
{
    const int count = LV_MAX(1, static_cast<int>(cells().size()));
    return _options.block || theme().metrics.tiny ? LV_MIN(2, count) : count;
}

int PowerMeter::cell_height() const
{
    const Theme &t = theme();
    return t.metrics.tiny ? 2 * t.fonts.small.cap + 6 : t.fonts.small.cap + (_options.block ? t.fonts.title.cap + t.px(38) : t.fonts.text.cap + t.px(34));
}

Extent PowerMeter::body(int width)
{
    const Theme &t = theme();
    const int count = static_cast<int>(cells().size()), rows = (count + columns() - 1) / columns();
    return {width == NATURAL ? t.metrics.column() : width, (label().empty() ? 0 : sizes::HEAD.of(t)) + LV_MAX(1, rows) * cell_height()};
}

void PowerMeter::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const std::vector<Cell> all = cells();
    const int head = label().empty() ? 0 : sizes::HEAD.of(t), across = columns(), high = cell_height(), pad = tiny ? 1 : t.px(10);
    p.text(t.body(), label(), {0, 0, box.w, head}, Align::Left, ink());
    for (int i = 0; i < static_cast<int>(all.size()); i++) {
        const Cell &one = all[static_cast<size_t>(i)];
        const int column = i % across, left = box.w * column / across, right = box.w * (column + 1) / across, top = head + i / across * high;
        const Box in = {left + (column ? pad : 0), top, right - left - (column ? 2 * pad : pad), high};
        if (column) {                                   // Between two of them
            p.rect({left, top + pad / 2, tiny ? 1 : LV_MAX(1, t.px(2)), high - pad}, 0, dividing_line(t, behind()));
        }
        p.text(t.fonts.small, sentence(word(one.name)), {in.x, in.y + (tiny ? 1 : t.px(6)), in.w, t.fonts.small.cap}, Align::Left, muted());
        const int number = in.y + (tiny ? 1 : t.px(6)) + t.fonts.small.cap + (tiny ? 3 : t.px(12));
        const Face &face = tiny ? t.fonts.small : _options.block ? t.fonts.title : t.fonts.text, &unit = t.fonts.small;
        const std::string text = one.number.empty() ? "--" : one.number;
        const Face &fits = text_width(face, text) + text_width(unit, one.unit) + (tiny ? 2 : t.px(6)) > in.w ? unit : face;
        const int wide = LV_MIN(text_width(fits, text) + 1, in.w);
        p.text(fits, text, {in.x, number + face.cap - fits.cap, wide, fits.cap}, Align::Left, one.number.empty() ? muted() : ink());
        if (!one.number.empty()) {
            p.text(unit, one.unit, {in.x + wide + (tiny ? 2 : t.px(5)), number + face.cap - unit.cap, in.w - wide, unit.cap}, Align::Left, muted());
        }
    }
}

Ref<PowerMeter> power_meter(lv_obj_t *parent, PowerMeterOptions options)
{
    return make_with<PowerMeter>(parent, std::move(options));
}

// --- Position -----------------------------------------------------------------------------------------------------

Position::Position(lv_obj_t *parent, PositionOptions options) : Sensed(parent, "position", {}, options.label, options.age, options.width), _options(std::move(options))
{
}

void Position::set(Fix fix, double latitude, double longitude)
{
    _options.fix = fix, _options.latitude = latitude, _options.longitude = longitude;
    resize();
}

void Position::set_satellites(std::optional<int> satellites)
{
    _options.satellites = satellites;
    resize();
}

void Position::set_moving(Maybe speed, Maybe course, Maybe altitude)
{
    _options.speed = speed, _options.course = course, _options.altitude = altitude;
    resize();
}

std::string Position::fix_words() const
{
    static constexpr const char *WORDS[] = {"not_known", "no_fix", "fix_2d", "fix_3d"};
    return joined({word(WORDS[static_cast<size_t>(_options.fix)]), _options.satellites ? word("satellites", {{"n", std::to_string(*_options.satellites)}}) : std::string()});
}

std::string Position::place(bool north) const
{
    if (!known()) {
        return "--";
    }
    const double degrees = north ? _options.latitude : _options.longitude;
    const bool negative = places::parts_of(degrees, _options.form).negative;
    return word("place", {{"degrees", places::text_of(degrees, _options.form)}, {"point", point_letters(north ? negative ? 8 : 0 : negative ? 12 : 4)}});
}

std::string Position::moving() const
{
    if (!known()) {
        return {};
    }
    const auto text = [](float value, Quantity quantity, int unit, float step) {
        const Unit &in = measures::unit_at(quantity, unit);
        return number_text(measures::rounded(measures::shown(value, in), step), step, in.label);
    };
    const Unit &speed = measures::unit_at(Quantity::Speed, static_cast<int>(_options.speed_unit));
    return joined({_options.speed ? text(*_options.speed, Quantity::Speed, static_cast<int>(_options.speed_unit), speed.step) : std::string(),
                   _options.course ? word("course", {{"degrees", number_text(motion::around(measures::rounded(*_options.course, 1)), 1, "\xC2\xB0")}, {"point", point_letters(motion::point_of(*_options.course, 8))}}) : std::string(),
                   _options.altitude ? word("high", {{"value", text(*_options.altitude, Quantity::Length, static_cast<int>(_options.altitude_unit), 1)}}) : std::string()});
}

std::string Position::says() const
{
    if (_options.fix == Fix::Unknown) {
        return {};
    }
    return joined({fix_words(), known() ? place(true) : std::string(), known() ? place(false) : std::string(), moving()});
}

Extent Position::body(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int row = tiny ? t.fonts.small.cap + 3 : t.fonts.title.cap + t.px(16), small = t.fonts.small.cap + (tiny ? 3 : t.px(16));
    width = width == NATURAL ? t.metrics.column() : width;
    const int above = tiny ? static_cast<int>(wrap_text(t.fonts.small, fix_words(), width - 8, 2).size()) : 1, below = tiny ? static_cast<int>(wrap_text(t.fonts.small, moving(), width, 2).size()) : 1;
    return {width, sizes::HEAD.of(t) + above * small + 2 * row + (moving().empty() ? 0 : below * small)};
}

void Position::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Face &small = t.fonts.small, &large = tiny ? t.fonts.small : t.fonts.title;
    const int row = large.cap + (tiny ? 3 : t.px(16)), dot = tiny ? 2 : t.px(6);
    int top = sizes::HEAD.of(t);
    p.text(t.body(), label().empty() ? word("position") : label(), {0, 0, box.w, top}, Align::Left, ink());
    // A dot in its colour, and the words, so that it isn't only a colour
    const uint32_t color = _options.fix == Fix::Unknown ? muted() : color_of(_options.fix == Fix::None ? Tone::Warning : Tone::Success);
    if (_options.fix >= Fix::Two || !t.skin.one_bit()) {
        p.disc(dot, top + small.cap / 2, dot, color);
    } else {
        p.circle(dot, top + small.cap / 2, dot, 1, color);
    }
    for (const std::string &line : wrap_text(small, sentence(fix_words()), box.w - 3 * dot - 2, tiny ? 2 : 1)) {
        p.text(small, line, {3 * dot + 2, top, box.w - 3 * dot - 2, small.cap}, Align::Left, muted());
        top += small.cap + (tiny ? 3 : t.px(16));
    }
    for (const bool north : {true, false}) {
        const Face &face = text_width(large, place(north)) > box.w ? t.body() : large;
        p.text(face, place(north), {0, top, box.w, large.cap}, Align::Left, known() ? ink() : muted());
        top += row;
    }
    for (const std::string &line : wrap_text(small, moving(), box.w, tiny ? 2 : 1)) {
        p.text(small, line, {0, top, box.w, small.cap}, Align::Left, muted());
        top += small.cap + 3;
    }
}

Ref<Position> position(lv_obj_t *parent, PositionOptions options)
{
    return make<Position>(parent, std::move(options));
}

} // namespace arx
