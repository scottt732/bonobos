#include "../near.hpp"
#include "../series.hpp"
#include "../sizes.hpp"

#include <cmath>

namespace arx {

// --- Distance -----------------------------------------------------------------------------------------------------

Distance::Distance(lv_obj_t *parent, DistanceOptions options) : Measured(parent, "distance", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.value)
{
}

void Distance::set(Maybe value)
{
    _options.value = value;
    _at.go(value, theme().quick());
    resize();
}

std::string Distance::text(float value) const
{
    return written(value, measures::unit_at(Quantity::Length, static_cast<int>(_options.unit)), _options.step);
}

std::string Distance::value_text() const
{
    if (!_options.value || in_range()) {
        return _options.value ? text(*_options.value) : std::string();
    }
    return *_options.value > _options.max ? "> " + text(_options.max) : "< " + text(_options.min);
}

std::string Distance::note() const
{
    return !in_range() ? word("out_of_range") : is_near() ? word("near") : std::string();
}

std::string Distance::says() const
{
    return !_options.value ? std::string() : in_range() ? joined({text(*_options.value), is_near() ? word("near") : std::string()}) : word("out_of_range");
}

void Distance::paint_picture(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int cy = box.cy(), eye = tiny ? 4 : t.px(14), high = tiny ? 9 : t.px(38), line = tiny ? 1 : t.px(3);
    const uint32_t edge = bit ? 0xFFFFFF : readable(t.colors().outline, behind(), 2), color = color_of(is_near() ? Tone::Warning : Tone::Primary);
    // The sensor at the left, and what it sees up to its end at the right
    p.rect({box.x, cy - high / 2, eye, high}, tiny ? 0 : t.px(4), edge);
    const int left = box.x + eye + (tiny ? 2 : t.px(6)), wide = box.right() - left - line;
    const auto x = [&](float value) { return left + to_whole(series::share_of(value, _options.min, _options.max) * static_cast<float>(wide)); };
    if (_options.near_at && !bit) {
        p.rect({left, cy - high / 2, x(*_options.near_at) - left, high}, tiny ? 0 : t.px(4), near_area(t, behind()));
    } else if (_options.near_at) {
        p.rect({x(*_options.near_at), cy - high / 2, 1, high}, 0, 0xFFFFFF);
    }
    p.rect({left, cy - (tiny ? 0 : 1), wide, tiny ? 1 : 2}, 0, edge);
    p.rect({box.right() - line, cy - high / 4, line, high / 2}, 0, edge);
    if (_at.known() && in_range()) {
        const int at = LV_CLAMP(left, x(_at.now()), box.right() - line);
        p.rect({left, cy - line, at - left, 2 * line}, line, color);
        p.rect({at - (tiny ? 1 : t.px(5)), cy - high / 2, tiny ? 3 : t.px(10), high}, tiny ? 0 : t.px(5), color);
    }
}

Ref<Distance> distance(lv_obj_t *parent, DistanceOptions options)
{
    return make<Distance>(parent, std::move(options));
}

// --- Presence -----------------------------------------------------------------------------------------------------

Presence::Presence(lv_obj_t *parent, PresenceOptions options) : Sensed(parent, "presence", {}, options.label, options.age, options.width), _options(std::move(options))
{
}

void Presence::set(std::optional<bool> there, std::string since)
{
    _options.there = there;
    _options.since = std::move(since);
    resize();
}

std::string Presence::says() const
{
    return _options.there ? joined({state(), _options.since.empty() ? std::string() : word("since", {{"time", _options.since}})}) : std::string();
}

Extent Presence::body(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, t.metrics.tiny ? (_options.there && !_options.since.empty() && !label().empty() ? 3 : 2) * (t.fonts.small.cap + 3) - 1 : t.px(76)};
}

void Presence::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit(), there = _options.there.value_or(false);
    const int size = tiny ? 2 * t.fonts.small.cap + 5 : box.h, cx = size / 2, gap = tiny ? 4 : t.px(18);
    const uint32_t color = color_of(Tone::Success), fill = !there ? behind() : bit ? 0xFFFFFF : color;
    if (there) {
        p.disc(cx, cx, size / 2 - 1, fill);
    } else {
        p.circle(cx, cx, size / 2 - 1, tiny ? 1 : t.px(3), bit ? 0xFFFFFF : readable(colors.outline, behind(), 2));
    }
    p.icon(icons::person, cx, cx, tiny ? 11 : t.icon(Size::Medium), there ? readable(bit ? 0 : colors.background.color, fill) : muted());
    const std::string note = !_options.there || _options.since.empty() ? std::string() : word("since", {{"time", _options.since}}), first = label().empty() ? sentence(state()) : label(), second = sentence(label().empty() ? note : joined({state(), note}));
    if (tiny) {
        int top = 1;
        for (const std::string &line : {first, sentence(label().empty() ? note : state()), sentence(label().empty() ? std::string() : note)}) {
            p.text(t.fonts.small, line, {size + gap, top, box.w - size - gap, t.fonts.small.cap}, Align::Left, top == 1 ? ink() : muted());
            top += t.fonts.small.cap + 3;
        }
        return;
    }
    const int left = size + gap, wide = box.w - left, body = t.body().cap, small = t.fonts.small.cap, between = tiny ? 3 : t.px(14), high = body + (second.empty() ? 0 : between + small), top = (box.h - high) / 2;
    p.text(t.body(), first, {left, top, wide, body}, Align::Left, ink());
    p.text(t.fonts.small, second, {left, top + body + between, wide, small}, Align::Left, muted());
}

Ref<Presence> presence(lv_obj_t *parent, PresenceOptions options)
{
    return make<Presence>(parent, std::move(options));
}

// --- Tank ---------------------------------------------------------------------------------------------------------

Tank::Tank(lv_obj_t *parent, TankOptions options) : Sensed(parent, "tank", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.level)
{
}

void Tank::set(Maybe level)
{
    _options.level = level;
    _at.go(level, theme().slow());
    resize();
}

std::string Tank::percent() const
{
    return number_text(measures::rounded(*_options.level, 1), 1, "%");
}

std::string Tank::amount() const
{
    if (!_options.level || !(_options.capacity > 0)) {
        return {};
    }
    const Unit &unit = measures::unit_at(Quantity::Volume, static_cast<int>(_options.unit));
    return word("amount_of", {{"amount", written(*_options.level / 100 * _options.capacity, unit, 0, false)}, {"all", written(_options.capacity, unit, 0)}});
}

std::string Tank::says() const
{
    return _options.level ? joined({percent(), zone() ? zone_words(*zone()) : std::string(), amount()}) : std::string();
}

Extent Tank::body(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, _options.height ? _options.height : sizes::VESSEL.of(t)};
}

void Tank::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Face &small = t.fonts.small;
    int marks = 0;                                      // How wide their words are
    for (const TankMark &one : _options.marks) {
        marks = LV_MAX(marks, text_width(small, one.label) + 1);
    }
    const int line = tiny ? 1 : t.px(4), tick = _options.marks.empty() ? 0 : tiny ? 3 : t.px(10), high = box.h, wide = LV_MIN(high * 7 / 10, box.w / 3);
    marks = LV_MIN(marks, box.w / 3);
    const Box can = {0, 0, wide, high};
    const int radius = LV_MIN(t.card_radius(), high / 5);
    const uint32_t edge = bit ? 0xFFFFFF : readable(t.colors().outline, behind(), 2), color = color_of(zone() ? zone()->tone : _options.tone);
    p.frame(can, radius, edge, line);
    const Box in = can.inset(2 * line);
    const auto y = [&](float percent) { return in.bottom() - to_whole(LV_CLAMP(0.0f, percent / 100, 1.0f) * static_cast<float>(in.h)); };
    if (_at.known() && _at.now() > 0) {
        const int top = LV_MIN(y(_at.now()), in.bottom() - (tiny ? 1 : t.px(3)));
        // Its lower corners follow those of the vessel, and what is in it is flat above
        const int corner = LV_MIN(LV_MAX(0, radius - line), (in.bottom() - top) / 2);
        p.rect({in.x, top, in.w, in.bottom() - top}, corner, color);
        if (in.bottom() - top > corner && y(_at.now()) > in.y + corner) {
            p.rect({in.x, top, in.w, corner}, 0, color);
        }
    }
    for (const TankMark &one : _options.marks) {
        const int at = y(one.at);
        p.rect({can.right(), at - line / 2, tick, line}, 0, edge);
        p.text(small, one.label, {can.right() + tick + (tiny ? 2 : t.px(5)), LV_CLAMP(0, at - small.cap / 2, high - small.cap), marks, small.cap}, Align::Left, muted());
    }
    const int left = can.right() + tick + marks + (marks ? tiny ? 6 : t.px(24) : tiny ? 6 : t.px(28)), room = box.w - left;
    const int number = tiny ? small.cap : t.fonts.display.cap, gap = tiny ? 3 : t.px(14);
    const std::string note = !_options.level ? sentence(word("not_known")) : zone() ? sentence(zone_words(*zone())) : std::string();
    const int all = (label().empty() ? 0 : small.cap + gap) + number + (note.empty() ? 0 : small.cap + gap) + (amount().empty() ? 0 : small.cap + gap);
    int top = (box.h - all) / 2;
    if (!label().empty()) {
        p.text(small, head_text(), {left, top, room, small.cap}, Align::Left, muted());
        top += small.cap + gap;
    }
    paint_number(p, {left, top, room, number}, _options.level ? number_text(measures::rounded(*_options.level, 1), 1) : "--", _options.level ? "%" : "", _options.level ? ink() : muted(), Align::Left);
    top += number + gap;
    for (const std::string &words : {note, amount()}) {
        if (!words.empty()) {
            p.text(small, words, {left, top, room, small.cap}, Align::Left, muted());
            top += small.cap + gap;
        }
    }
}

Ref<Tank> tank(lv_obj_t *parent, TankOptions options)
{
    return make<Tank>(parent, std::move(options));
}

// --- Scale --------------------------------------------------------------------------------------------------------

Scale::Scale(lv_obj_t *parent, ScaleOptions options) : Sensed(parent, "scale", options.id, options.label, options.age, options.width), _options(std::move(options))
{
    _middle = true;
    tell("-tare", "tare", true, _options.on_tare);
}

void Scale::set(Maybe weight, bool stable)
{
    _options.weight = weight;
    _options.stable = stable;
    resize();
}

void Scale::set_tare(float tare)
{
    _options.tare = tare;
    resize();
}

std::string Scale::text(float weight, bool with_unit) const
{
    return written(weight, measures::unit_at(Quantity::Mass, static_cast<int>(_options.unit)), _options.step, with_unit);
}

std::string Scale::note() const
{
    if (!_options.weight) {
        return word("not_known");
    }
    return joined({too_heavy() ? word("too_heavy") : word(_options.stable ? "stable" : "settling"), _options.tare > 0 ? word("tare_of", {{"value", text(_options.tare, true)}}) : std::string()});
}

std::string Scale::says() const
{
    return !_options.weight ? std::string() : too_heavy() ? note() : joined({text(*_options.weight, true), note()});
}

Extent Scale::body(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap;
    const int wide = width == NATURAL ? t.metrics.column() : width, lines = tiny ? static_cast<int>(wrap_text(t.fonts.small, note(), wide, 2).size()) : 1;
    return {wide, (label().empty() ? 0 : small + gap) + (tiny ? small : t.fonts.display.cap) + lines * (gap + small) + 2};
}

void Scale::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap, high = tiny ? small : t.fonts.display.cap;
    int top = 1;
    if (!label().empty()) {
        p.text(t.fonts.small, head_text(), {0, top, box.w, small}, Align::Center, muted());
        top += small + gap;
    }
    const bool shows = _options.weight && !too_heavy();
    paint_number(p, {0, top, box.w, high}, shows ? text(*_options.weight, false) : "--", shows ? measures::unit_at(Quantity::Mass, static_cast<int>(_options.unit)).label : "", shows && _options.stable ? ink() : muted());
    top += high + gap;
    for (const std::string &line : wrap_text(t.fonts.small, sentence(note()), box.w, tiny ? 2 : 1)) {
        p.text(t.fonts.small, line, {0, top, box.w, small}, Align::Center, too_heavy() ? color_of(Tone::Danger, 4.5f) : muted());
        top += small + gap;
    }
}

Ref<Scale> scale(lv_obj_t *parent, ScaleOptions options)
{
    return make_with<Scale>(parent, std::move(options));
}

// --- Pulse --------------------------------------------------------------------------------------------------------

Pulse::Pulse(lv_obj_t *parent, PulseOptions options) : Sensed(parent, "pulse", {}, options.label, options.age, options.width), _options(std::move(options))
{
}

void Pulse::set(Maybe rate, Maybe oxygen)
{
    _options.rate = rate;
    _options.oxygen = oxygen;
    resize();
}

void Pulse::set_worn(bool worn)
{
    if (worn != _options.worn) {
        _options.worn = worn;
        _options.rate.reset(), _options.oxygen.reset();
        invalidate();
    }
}

std::string Pulse::note() const
{
    return !_options.worn ? word("not_worn") : !_options.rate ? word("measuring") : zone() ? zone_words(*zone()) : std::string();
}

std::string Pulse::says() const
{
    if (!_options.worn) {
        return word("not_worn");
    }
    if (!_options.rate && !_options.oxygen) {
        return {};
    }
    const std::string rate = _options.rate ? word("beats", {{"n", number_text(measures::rounded(*_options.rate, 1), 1)}}) : std::string();
    return joined({rate, zone() ? zone_words(*zone()) : std::string(), _options.oxygen ? word("oxygen_is", {{"value", number_text(measures::rounded(*_options.oxygen, 1), 1, "%")}}) : std::string()});
}

Extent Pulse::body(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap;
    return {width == NATURAL ? t.metrics.column() : width, (label().empty() ? 0 : small + gap) + (tiny ? 11 : t.fonts.display.cap) + gap + small + 2};
}

void Pulse::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, with_oxygen = _options.with_oxygen || _options.oxygen;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap, high = tiny ? 11 : t.fonts.display.cap, heart = tiny ? 11 : t.icon(Size::Large);
    int top = 1;
    if (!label().empty()) {
        p.text(t.fonts.small, head_text(), {0, top, box.w, small}, Align::Left, muted());
        top += small + gap;
    }
    const bool shows = _options.worn && _options.rate, has = _options.worn && _options.oxygen;
    p.icon(icons::heart, heart / 2, top + high / 2, heart, shows ? color_of(zone() ? zone()->tone : Tone::Danger) : muted(), shows ? 1.5f : 1);
    const int left = heart + gap, wide = with_oxygen ? (box.w - left) * (tiny ? 50 : 55) / 100 : box.w - left;
    paint_number(p, {left, top, wide, high}, shows ? number_text(measures::rounded(*_options.rate, 1), 1) : "--", shows ? word("bpm") : std::string(), shows ? ink() : muted(), Align::Left);
    if (with_oxygen) {
        const int from = left + wide + gap;
        paint_number(p, {from, top, box.w - from, high}, has ? number_text(measures::rounded(*_options.oxygen, 1), 1) : "--", has ? "%" : "", has ? ink() : muted(), Align::Left);
        p.text(t.fonts.small, sentence(word("oxygen")), {from, top + high + gap, box.w - from, small}, Align::Left, muted());
    }
    const int from = tiny ? 0 : left, rest = with_oxygen ? left + wide : box.w;         // A tiny one needs all of it
    p.text(t.fonts.small, sentence(note()), {from, top + high + gap, rest - from, small}, Align::Left, muted());
}

Ref<Pulse> pulse(lv_obj_t *parent, PulseOptions options)
{
    return make<Pulse>(parent, std::move(options));
}

} // namespace arx
