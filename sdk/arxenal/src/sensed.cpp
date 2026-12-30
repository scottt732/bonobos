#include "../sensed.hpp"
#include "../confirm.hpp"
#include "../motion.hpp"
#include "../sizes.hpp"

#include <cmath>

namespace arx {

std::string zone_words(const Zone &zone)
{
    const std::string words = zone.word.empty() ? std::string() : word(zone.word);
    return words.empty() ? zone.word : words;
}

const Zone *zone_at(const std::vector<Zone> &zones, float value)
{
    std::vector<measures::Span> spans;
    for (const Zone &one : zones) {
        spans.push_back({one.from, one.to});
    }
    const int at = measures::among(spans, value);
    return at < 0 ? nullptr : &zones[static_cast<size_t>(at)];
}

const Zone *zone_written(const std::vector<Zone> &zones, float value, const Unit &unit, float step)
{
    const float each = step > 0 ? step : unit.step, unsure = each / 1000;       // The ends are converted, too, and may be a little beside what they stand for
    std::vector<measures::Span> spans;
    for (const Zone &one : zones) {
        spans.push_back({measures::shown(one.from, unit) - unsure, measures::shown(one.to, unit) - unsure});
    }
    const int at = measures::among(spans, measures::rounded(measures::shown(value, unit), each));
    return at < 0 ? nullptr : &zones[static_cast<size_t>(at)];
}

std::string sentence(std::string words)
{
    if (!words.empty() && words[0] >= 'a' && words[0] <= 'z') {
        words[0] = static_cast<char>(words[0] - 'a' + 'A');
    }
    return words;
}

std::string written(float value, const Unit &unit, float step, bool with_unit)
{
    const float each = step > 0 ? step : unit.step;
    return number_text(measures::rounded(measures::shown(value, unit), each), each, with_unit ? unit.label : std::string());
}

std::string age_words(int seconds)
{
    if (seconds <= 0) {
        return word("just_now");
    }
    const std::pair<const char *, int> units[] = {{"n_days", 86400}, {"n_hours", 3600}, {"n_minutes", 60}, {"n_seconds", 1}};
    for (const auto &[id, length] : units) {
        if (seconds >= length) {
            return word("ago", {{"time", word(id, {{"n", std::to_string(seconds / length)}})}});
        }
    }
    return {};
}

// --- Sensed -------------------------------------------------------------------------------------------------------

static std::string id_or(const char *name, std::string id, const std::string &label)
{
    return !id.empty() ? id : make_id(label).empty() ? std::string(name) : std::string();
}

Sensed::Sensed(lv_obj_t *parent, const char *name, std::string id, const std::string &label, std::optional<int> age, int width)
    : Component(parent, id_or(name, std::move(id), label), label), _age(age)
{
    set_width(width);
}

void Sensed::set_age(std::optional<int> seconds)
{
    if (seconds != _age) {
        const bool other = seconds.has_value() != _age.has_value();
        _age = seconds;
        other ? resize() : invalidate();
    }
}

std::string Sensed::reads() const
{
    const std::string words = says(), value = words.empty() ? word("not_known") : words;
    return joined({label().empty() ? value : word("label_and_value", {{"label", label()}, {"value", value}}), _age ? age_words(*_age) : std::string()});
}

void Sensed::put_below(std::function<Ref<Component>()> make)
{
    _makes = std::move(make);
}

void Sensed::restyled()
{
    if (const std::function<Ref<Component>()> make = std::exchange(_makes, nullptr)) {
        show_overflow(obj());                           // Its focus mark and its shadow go beyond this
        _part = make();
        // With another skin it is as high as that makes it, and hears of that after this
        lv_obj_add_event_cb(_part->obj(), [](lv_event_t *e) { static_cast<Sensed *>(lv_event_get_user_data(e))->resize(); }, LV_EVENT_SIZE_CHANGED, this);
    }
}

void Sensed::tell(const char *ending, const char *what, bool undone, std::function<void()> callback)
{
    if (!callback) {
        return;
    }
    put_below([this, ending, what, undone, callback = std::move(callback)]() -> Ref<Component> {
        if (undone) {
            ButtonOptions options;
            options.label = word(what);
            options.id = id() + ending;
            options.variant = Variant::Soft;
            options.tone = Tone::Neutral;
            options.size = Size::Small;
            options.on_press = callback;
            return button(obj(), std::move(options));
        }
        HoldToConfirmOptions options;
        options.label = word(what);
        options.id = id() + ending;
        options.on_confirm = callback;
        return hold_to_confirm(obj(), std::move(options));
    });
}

void Sensed::enabled_changed()
{
    if (_part) {
        _part->set_enabled(enabled(), why_disabled());
    }
}

int Sensed::age_height() const
{
    const Theme &t = theme();
    return _age ? t.fonts.small.cap + (t.metrics.tiny ? 3 : t.px(14)) : 0;
}

Extent Sensed::measure(int width)
{
    const Theme &t = theme();
    const Extent own = body(width);
    _body = own.h;
    int high = own.h + age_height();
    if (_part && _part->obj()) {
        const int gap = t.metrics.tiny ? 3 : t.px(16);
        lv_obj_align(_part->obj(), _middle ? LV_ALIGN_TOP_MID : LV_ALIGN_TOP_LEFT, 0, high + gap);
        high += gap + lv_obj_get_style_height(_part->obj(), LV_PART_MAIN);
    }
    return {own.w, high};
}

void Sensed::paint(Painter &p)
{
    const Theme &t = theme();
    paint_body(p, {0, 0, bounds().w, _body});
    if (_age) {
        p.text(t.fonts.small, sentence(age_words(*_age)), {0, _body + age_height() - t.fonts.small.cap - 1, bounds().w, t.fonts.small.cap}, _middle ? Align::Center : Align::Left, muted());
    }
}

void Sensed::paint_number(Painter &p, Box box, const std::string &number, const std::string &unit, uint32_t color, Align align) const
{
    const Theme &t = theme();
    const Face &body = t.body();
    const bool close = unit_after(unit) == unit;        // As in 50% and 21°
    const int after = unit.empty() ? 0 : text_width(body, unit) + (t.metrics.tiny ? (close ? 1 : 3) : t.px(close ? 3 : 8));
    const Face *face = &t.fonts.display;
    for (const Face *smaller : {&t.fonts.title, &t.fonts.text, &t.fonts.small}) {
        face = text_width(*face, number) + after + 2 > box.w || face->cap > box.h ? smaller : face;
    }
    const int wide = LV_MIN(text_width(*face, number) + 2, box.w - after), left = align == Align::Left ? box.x : box.x + (box.w - wide - after) / 2, top = box.cy() - face->cap / 2;
    p.text(*face, number, {left, top, wide, face->cap}, Align::Left, color);
    if (after) {                                        // On the same baseline
        p.text(body, unit, {left + wide, top + face->cap - body.cap, after, body.cap}, Align::Right, muted());
    }
}

// --- Measured -----------------------------------------------------------------------------------------------------

std::vector<std::string> Measured::tiny_notes(int width) const
{
    std::vector<std::string> all;
    for (const std::string &words : {value_text().empty() ? word("not_known") : note(), aside()}) {
        for (std::string &line : wrap_text(theme().fonts.small, sentence(words), width, 2)) {
            all.push_back(std::move(line));
        }
    }
    return all;
}

bool Measured::notes_fit(int width) const
{
    const Theme &t = theme();
    const std::string left = value_text().empty() ? word("not_known") : note(), right = aside();
    return left.empty() || right.empty() || text_width(t.fonts.small, sentence(left)) + text_width(t.fonts.small, sentence(right)) + 2 + t.metrics.gap <= width;
}

Extent Measured::body(int width)
{
    const Theme &t = theme();
    if (t.metrics.tiny) {
        width = width == NATURAL ? t.metrics.column() : width;
        return {width, sizes::HEAD.of(t) + picture() + (has_notes() ? static_cast<int>(tiny_notes(width).size()) * (t.fonts.small.cap + 3) : 0)};
    }
    width = width == NATURAL ? t.metrics.column() : width;
    const int line = t.fonts.small.cap + t.px(12);
    return {width, sizes::HEAD.of(t) + picture() + (!has_notes() ? 0 : notes_fit(width) ? line : 2 * line)};
}

void Measured::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const Face &face = t.metrics.tiny ? t.fonts.small : t.fonts.title;
    const std::string text = value_text(), value = text.empty() ? "--" : text;
    const int high = sizes::HEAD.of(t), wide = LV_MIN(text_width(face, value) + 1, box.w * 7 / 10);
    p.text(face, value, {box.w - wide, 0, wide, high}, Align::Right, text.empty() ? muted() : value_color());
    p.text(t.body(), title(), {0, 0, box.w - wide - t.metrics.gap, high}, Align::Left, ink());
    paint_picture(p, {0, high, box.w, picture()});
    if (has_notes() && t.metrics.tiny) {
        int top = high + picture() + 2;
        for (const std::string &line : tiny_notes(box.w)) {
            p.text(t.fonts.small, line, {0, top, box.w, t.fonts.small.cap}, Align::Left, muted());
            top += t.fonts.small.cap + 3;
        }
    } else if (has_notes()) {
        const Face &small = t.fonts.small;
        const std::string left = text.empty() ? sentence(word("not_known")) : sentence(note()), right = sentence(aside());
        const int last = box.h - small.cap - 1;
        if (!notes_fit(box.w)) {
            p.text(small, left, {0, last - small.cap - t.px(12), box.w, small.cap}, Align::Left, muted());
            p.text(small, right, {0, last, box.w, small.cap}, Align::Left, muted());
            return;
        }
        p.text(small, right, {0, last, box.w, small.cap}, Align::Right, muted());
        p.text(small, left, {0, last, box.w, small.cap}, Align::Left, muted());
    }
}

void Measured::paint_zones(Painter &p, Box box, const std::vector<Zone> &zones, const std::function<float(float)> &share, bool known, float at, Tone tone) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int high = sizes::ZONES_LINE.of(t), thumb = sizes::ZONES_VALUE.of(t), middle = box.cy();
    if (zones.empty()) {
        p.track({box.x, middle - high / 2, box.w, high}, 0, known ? at : 0, color_of(tone));
        return;
    }
    const Box line = {box.x + thumb / 2, middle - high / 2, box.w - thumb, high};
    const auto x = [&](float value) { return line.x + to_whole(LV_CLAMP(0.0f, share(value), 1.0f) * static_cast<float>(line.w)); };
    const int gap = tiny ? 1 : LV_MAX(1, t.px(3));
    if (bit) {
        p.rect({line.x, middle, line.w, 1}, 0, 0xFFFFFF);
    }
    float lowest = zones[0].from, highest = zones[0].to;
    for (const Zone &one : zones) {
        lowest = LV_MIN(lowest, one.from), highest = LV_MAX(highest, one.to);
    }
    for (const Zone &one : zones) {
        const int from = one.from == lowest ? line.x : x(one.from), to = one.to == highest ? line.right() : x(one.to);
        if (to <= from) {
            continue;
        }
        if (bit) {                                      // Where one ends and the next begins
            p.rect({to - 1, line.y - 1, 1, high + 2}, 0, 0xFFFFFF);
            p.rect({from, line.y - 1, 1, high + 2}, 0, 0xFFFFFF);
        } else {
            p.rect({from, line.y, LV_MAX(1, to - from - (to < line.right() ? gap : 0)), high}, LV_MIN(t.control_radius(high), t.px(4)), known ? readable(tone_color(t, one.tone), behind(), 2) : dividing_line(t, behind()));
        }
    }
    if (known) {
        const int cx = line.x + to_whole(LV_CLAMP(0.0f, at, 1.0f) * static_cast<float>(line.w)), half = thumb / 2;
        p.disc(cx, middle, half, bit ? 0 : behind());
        p.disc(cx, middle, half - (tiny ? 1 : t.px(4)), color_of(tone));
        if (bit) {
            p.circle(cx, middle, half, 1, 0xFFFFFF);
        }
    }
}

// --- Faced --------------------------------------------------------------------------------------------------------

Extent Faced::face(int width) const
{
    const int size = LV_MIN(_size ? _size : sizes::FACE.of(theme()), width == NATURAL ? 10000 : width);
    return {size, size};
}

static int caption_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 3 : theme.px(14);
}

Extent Faced::body(int width)
{
    const Theme &t = theme();
    const Extent face = this->face(width);
    if (t.metrics.tiny) {                               // Beside each other
        const int wide = width == NATURAL ? LV_MIN(t.metrics.column(), face.w + 60) : width, rows = (label().empty() ? 0 : 1) + static_cast<int>(wrap_text(t.fonts.small, caption(), wide - face.w - 4, 5).size());
        return {wide, LV_MAX(face.h, rows * (t.fonts.small.cap + 3))};
    }
    const int wide = width == NATURAL ? face.w : width, lines = static_cast<int>(wrap_text(t.fonts.text, caption(), wide, 2).size()), line = t.fonts.text.cap + t.px(12);
    return {wide, face.h + (label().empty() ? 0 : caption_gap(t) + t.fonts.small.cap) + (caption().empty() ? 0 : caption_gap(t) + LV_MAX(1, lines) * line - t.px(10))};
}

void Faced::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const Face &small = t.fonts.small;
    const Extent face = this->face(box.w);
    if (t.metrics.tiny) {
        paint_face(p, {0, (box.h - face.h) / 2, face.w, face.h});
        const int left = face.w + 4, room = box.w - left;
        int top = 1;
        p.text(small, head_text(), {left, top, room, small.cap}, Align::Left, muted());
        top += label().empty() ? 0 : small.cap + 3;
        for (const std::string &line : wrap_text(small, caption(), room, 5)) {
            p.text(small, line, {left, top, room, small.cap}, Align::Left, caption_color());
            top += small.cap + 3;
        }
        return;
    }
    paint_face(p, {(box.w - face.w) / 2, 0, face.w, face.h});
    int top = face.h;
    if (!label().empty()) {
        p.text(small, head_text(), {0, top + caption_gap(t), box.w, small.cap}, Align::Center, muted());
        top += caption_gap(t) + small.cap;
    }
    top += caption_gap(t);
    for (const std::string &line : wrap_text(t.fonts.text, caption(), box.w, 2)) {
        p.text(t.fonts.text, line, {0, top, box.w, t.fonts.text.cap}, Align::Center, caption_color());
        top += t.fonts.text.cap + t.px(12);
    }
}

// --- MaybeTween ----------------------------------------------------------------------------------------------------------

void MaybeTween::go(Maybe to, uint32_t ms)
{
    _around.reset();
    if (to) {
        _known ? _at.go(*to, ms) : _at.jump(*to);
    }
    _known = to.has_value();
}

void MaybeTween::turn(Maybe to, uint32_t ms)
{
    if (to) {
        if (_known) {
            const float turn = motion::turn(motion::around(_at.now()), motion::around(*to));
            _at.jump(motion::around(_at.now()));
            _at.go(_at.now() + turn, ms);
            _around = motion::around(*to);
        } else {
            _at.jump(*to), _around.reset();
        }
    }
    _known = to.has_value();
}

} // namespace arx
