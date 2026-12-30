#include "../shaping.hpp"
#include "../series.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

static std::string name_or(const std::string &label, const char *what)
{
    return label.empty() ? word(what) : label;
}

static int picture_height(const Theme &theme, int height)
{
    return height > 0 ? height : sizes::CHART.of(theme);
}

static uint32_t strong(const Theme &theme, Tone tone, uint32_t behind)
{
    return theme.skin.one_bit() ? 0xFFFFFF : readable(tone_color(theme, tone), behind, 3);
}

static uint32_t faint(const Theme &theme, uint32_t behind)
{
    return theme.skin.one_bit() ? 0xFFFFFF : dividing_line(theme, behind);
}

std::string time_text(float ms)
{
    return ms < 9.95f ? number_text(ms, 0.1f, "ms") : ms < 999.5f ? number_text(ms, 1, "ms") : number_text(ms / 1000, ms < 9995 ? 0.01f : 0.1f, "s");
}

std::string place_text(float share, int steps)
{
    return number_text(share * 100, (steps > 0 ? steps : scales::STEPS) > 100 ? 0.1f : 1, "%");
}

std::string hz_text(float hz)
{
    return hz < 999.5f ? number_text(hz, 1, "Hz") : number_text(hz / 1000, 0.1f, "kHz");
}

// --- Envelope -----------------------------------------------------------------------------------------------------

Envelope::Envelope(lv_obj_t *parent, EnvelopeOptions options) : Parted(parent, id_or(options.id, options.label, "envelope"), options.label), _options(std::move(options))
{
    if (_options.stages.empty()) {
        _options.stages = envelopes::adsr();
    }
    build();
    set_width(_options.width);
    set_touchable(true);
}

std::string Envelope::name(size_t stage) const
{
    const EnvelopeStage &one = _options.stages[stage];
    if (!one.label.empty()) {
        return one.label;
    }
    const std::string known = word("stage_" + one.id);
    return known.empty() ? one.id : known;
}

std::string Envelope::label_of(int part) const
{
    const Meant &is = _meant[static_cast<size_t>(part)];
    const EnvelopeStage &one = _options.stages[is.stage];
    const std::string all = word("label_and_part", {{"label", name_or(label(), "envelope")}, {"part", heard_of(is.stage)}});
    const char *more = is.what == 'c' ? "curve" : is.what == 'l' && !one.lasts() ? "level" : nullptr;
    return more ? word("label_and_part", {{"label", all}, {"part", heard_name(one.id + "-" + more, word(std::string("part_") + more))}}) : all;
}

void Envelope::parts_renamed()
{
    for (int i = 0; i < count(); i++) {
        piece(i).label = label_of(i);
    }
}

void Envelope::build()
{
    std::vector<std::string> ids, names;
    for (const EnvelopeStage &one : _options.stages) {
        ids.push_back(one.id), names.push_back(one.label);
    }
    give_ids(ids, names);
    std::vector<ControlPart> parts;
    std::vector<std::vector<int>> places;
    _meant.clear();
    for (size_t i = 0; i < _options.stages.size(); i++) {
        EnvelopeStage &one = _options.stages[i];
        one.id = ids[i];
        std::vector<int> place;
        const auto add = [&](char what, const std::string &ending, Travel way, float value, const std::optional<float> &standard, const Says &says) {
            ControlPart part;
            part.ending = "-" + one.id + ending;
            part.way = std::move(way);
            part.value = within(part.way.min(), value, part.way.max(), part.way.min());
            part.unit = what == 't' ? "ms" : "";
            part.standard = standard;
            part.says = says;
            place.push_back(static_cast<int>(parts.size()));
            _meant.push_back({i, what});
            part.label = label_of(static_cast<int>(parts.size()));
            parts.push_back(std::move(part));
            return parts.back().value;
        };
        if (one.place) {
            one.time.reset();                           // With both the place counts
            one.place = add('p', "", envelopes::way_of(one, times()), *one.place, one.default_place, one.time_says);
        } else if (one.time) {
            one.time = add('t', "", times(), *one.time, one.default_time, one.time_says);
        }
        if (one.level && !one.fixed) {
            one.level = add('l', one.lasts() ? "" : "-level", envelopes::level_way(one), *one.level, one.default_level, one.level_says);
        }
        if (!one.lasts() && _options.curves) {
            one.curve = add('c', "-curve", Travel(-1, 1, 0.05f, {}, 0, {{0}}), one.curve, 0, {});
        }
        if (!place.empty()) {
            places.push_back(std::move(place));
        }
    }
    set_parts(std::move(parts), std::move(places));
}

std::optional<float> &Envelope::value_of(EnvelopeStage &stage, char what)
{
    return what == 'p' ? stage.place : what == 't' ? stage.time : stage.level;
}

void Envelope::set_stages(std::vector<EnvelopeStage> stages)
{
    stages = stages.empty() ? envelopes::adsr() : std::move(stages);        // As it is made without any
    const std::vector<EnvelopeStage> before = std::exchange(_options.stages, std::move(stages));
    const std::vector<Meant> meant = _meant;
    std::vector<bool> had;
    for (int i = 0; i < count(); i++) {
        had.push_back(has_finger(i));
    }
    build();
    for (size_t i = 0; i < had.size(); i++) {           // What a finger has stays where that is, and what these say of it waits
        if (had[i] && meant[i].what != 'c') {
            const std::string id = before[meant[i].stage].id;
            EnvelopeStage was = before[meant[i].stage];
            if (const int part = static_cast<int>(i); part < count() && _meant[i].what == meant[i].what && _options.stages[_meant[i].stage].id == id) {
                EnvelopeStage &now = _options.stages[_meant[i].stage];
                const Maybe said = value_of(now, meant[i].what);
                set_part(part, *value_of(was, meant[i].what));
                value_of(now, meant[i].what) = piece(part).value;
                waits(part, [this, id, said, level = meant[i].what == 'l'] { level ? set(id, {}, said) : set(id, said, {}); });
            }
        }
    }
}

void Envelope::set_time_says(const std::string &stage, Says says)
{
    set_words(stage, true, std::move(says));
}

void Envelope::set_level_says(const std::string &stage, Says says)
{
    set_words(stage, false, std::move(says));
}

void Envelope::set_words(const std::string &stage, bool time, Says says)
{
    for (size_t i = 0; i < _options.stages.size(); i++) {
        EnvelopeStage &one = _options.stages[i];
        if (one.id == stage) {
            Says &mine = time ? one.time_says : one.level_says;
            mine = std::move(says);
            if (const int part = part_of(i, !time ? 'l' : one.place ? 'p' : 't'); part >= 0) {
                piece(part).says = mine;
            }
            invalidate();
            changed();
        }
    }
}

bool Envelope::set(const std::string &stage, Maybe time, Maybe level)
{
    for (size_t i = 0; i < _options.stages.size(); i++) {
        EnvelopeStage &one = _options.stages[i];
        if (one.id != stage) {
            continue;
        }
        for (const char what : {one.place ? 'p' : 't', 'l'}) {
            const Maybe to = what == 'l' ? level : time;
            if (const int part = part_of(i, what); to && part >= 0 && !waits(part, [this, stage, to, what] { what == 'l' ? set(stage, {}, to) : set(stage, to, {}); })) {
                set_part(part, *to);
                value_of(one, what) = this->piece(part).value;
            }
        }
        return true;
    }
    return false;
}

void Envelope::reset()
{
    const Ref<Envelope> self(this);
    for (int i = 0; self && i < count(); i++) {
        if (piece(i).standard) {
            land(i, piece(i).way.taken(*piece(i).standard, piece(i).value));
        }
    }
}

int Envelope::part_of(size_t stage, char what) const
{
    for (size_t i = 0; i < _meant.size(); i++) {
        if (_meant[i].stage == stage && _meant[i].what == what) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int Envelope::level_part(size_t stage) const
{
    for (size_t i = stage; i < _options.stages.size(); i++) {
        if (_options.stages[i].level) {
            return part_of(i, 'l');
        }
    }
    return -1;
}

void Envelope::part_changed(int index)
{
    const Meant &is = _meant[static_cast<size_t>(index)];
    EnvelopeStage &one = _options.stages[is.stage];
    const float value = piece(index).value;
    if (is.what == 'c') {
        one.curve = value;
    } else {
        value_of(one, is.what) = value;
    }
    const std::string id = one.id;
    call(_options.on_change, id, is.what == 't' ? "time" : is.what == 'p' ? "place" : is.what == 'l' ? "level" : "curve", value);
}

std::string Envelope::part_says(int index, float value) const
{
    const Meant &is = _meant[static_cast<size_t>(index)];
    const char what = is.what;
    return what == 't' ? time_text(value) : what == 'p' ? place_text(value, _options.stages[is.stage].steps) : what == 'l' ? place_text(value, LV_MAX(100, _options.stages[is.stage].level_steps)) : number_text(value * 100, 5);
}

std::string Envelope::reads() const
{
    std::vector<std::string> all;
    for (size_t i = 0; i < _options.stages.size(); i++) {
        const EnvelopeStage &one = _options.stages[i];
        const int length = part_of(i, one.place ? 'p' : 't'), level = part_of(i, 'l');
        const std::string says = joined({length >= 0 ? heard(length) : std::string(), level >= 0 ? heard(level) : one.lasts() ? number_text(envelopes::level_of(_options.stages, i) * 100, 1, "%") : std::string()});
        all.push_back(word("name_and_value", {{"name", heard_of(i)}, {"value", says}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "envelope")}, {"value", joined(all)}});
}

Extent Envelope::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, true) + picture_height(t, _options.height) + (t.metrics.tiny ? 0 : t.px(10) + t.fonts.small.cap + t.px(4))};
}

Box Envelope::picture() const
{
    const Theme &t = theme();
    const int side = t.metrics.tiny ? 2 : t.px(16), top = title_height(t, true) + (t.metrics.tiny ? 2 : t.px(12));
    return {side, top, bounds().w - 2 * side, title_height(t, true) + picture_height(t, _options.height) - top - (t.metrics.tiny ? 2 : t.px(2))};
}

lv_point_t Envelope::grip(size_t stage) const
{
    const envelopes::Span span = envelopes::picture_of(_options.stages, times())[stage];
    const Box box = picture();
    const float x = !_options.stages[stage].lasts() ? span.to_x : (span.from_x + span.to_x) / 2;
    return {box.x + to_whole(x * static_cast<float>(box.w)), box.bottom() - to_whole(span.to_y * static_cast<float>(box.h))};
}

Box Envelope::stop_box(int stop) const
{
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const lv_point_t at = grip(stage_at(stop));
    const int half = theme().metrics.tiny ? 3 : theme().px(16);
    return {at.x - half, at.y - half, 2 * half + 1, 2 * half + 1};
}

void Envelope::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = picture();
    const uint32_t color = strong(t, _options.tone, behind()), muted = readable(t.colors().muted, behind());
    const int stop = focused_stop(), marked = named(marked_part()), in_hand = marked >= 0 ? marks_held() ? marked : -1 : this->in_hand(), shown = marked >= 0 ? marked : in_hand >= 0 ? in_hand : first_in(stop);
    std::string says;
    if (shown >= 0) {
        const Meant &is = _meant[static_cast<size_t>(shown)];
        const std::string &id = _options.stages[is.stage].id;
        const std::string called = is.what == 'c' ? written_name(id + "-curve", word("part_curve")) : written_name(id, name(is.stage)), value = written(shown);
        says = value.empty() || called.empty() ? called + value : word("name_and_value", {{"name", called}, {"value", value}});
    }
    paint_title(p, label(), says, bounds().w, behind(), in_hand >= 0);
    p.rect({box.x, box.bottom(), box.w, tiny ? 1 : t.stroke()}, 0, faint(t, behind()));
    const std::vector<envelopes::Span> spans = envelopes::picture_of(_options.stages, times());
    const auto x_of = [&](float share) { return box.x + to_whole(share * static_cast<float>(box.w)); };
    const auto y_of = [&](float share) { return box.bottom() - to_whole(share * static_cast<float>(box.h)); };
    const int line = tiny ? 1 : LV_MAX(2, t.px(5)), each = tiny ? 4 : LV_MAX(1, t.px(4));
    std::vector<lv_point_t> points;
    for (size_t i = 0; i < spans.size(); i++) {
        const envelopes::Span &span = spans[i];
        const int from = x_of(span.from_x), to = x_of(span.to_x);
        const float curve = !_options.stages[i].lasts() ? _options.stages[i].curve : 0;
        for (int x = from; x < to; x += each) {
            const float share = envelopes::bend(static_cast<float>(x - from) / static_cast<float>(LV_MAX(1, to - from)), curve);
            points.push_back({x, y_of(span.from_y + (span.to_y - span.from_y) * share)});
        }
        points.push_back({to, y_of(span.to_y)});
        if (!tiny && i + 1 < spans.size()) {            // Where one ends and the next begins
            for (int y = box.y; y < box.bottom(); y += t.px(12)) {
                p.rect({to, y, 1, t.px(5)}, 0, faint(t, behind()));
            }
        }
    }
    for (size_t i = 0; !bit && i + 1 < points.size(); i++) {
        const int top = (points[i].y + points[i + 1].y) / 2;
        p.rect({static_cast<int>(points[i].x), top, static_cast<int>(points[i + 1].x - points[i].x), box.bottom() - top}, 0, area_color(t, _options.tone, behind()));
    }
    for (size_t i = 0; i < spans.size(); i++) {         // One line where it is straight, as many short ones are rough
        const envelopes::Span &span = spans[i];
        if (_options.stages[i].lasts() || _options.stages[i].curve == 0) {
            p.line(x_of(span.from_x), y_of(span.from_y), x_of(span.to_x), y_of(span.to_y), line, color);
            continue;
        }
        for (size_t k = 0; k + 1 < points.size(); k++) {
            if (points[k].x >= x_of(span.from_x) && points[k + 1].x <= x_of(span.to_x)) {
                p.line(points[k].x, points[k].y, points[k + 1].x, points[k + 1].y, line, color);
            }
        }
    }
    for (int i = 0; i < stops(); i++) {
        const lv_point_t at = grip(stage_at(i));
        const bool here = in_hand >= 0 && place_of(in_hand) == i;
        const int radius = tiny ? 2 : t.px(11);
        paint_part(p, can_use(i), {at.x - radius, at.y - radius, 2 * radius + 1, 2 * radius + 1}, [&] {
            p.disc(at.x, at.y, radius, color);
            if (!here) {
                p.disc(at.x, at.y, radius - (tiny ? 1 : t.px(4)), bit ? 0 : behind());
            }
        });
    }
    const auto name_of = [&](size_t i) { return written_name(_options.stages[i].id, name(i)); };
    bool whole = true;                                  // One name that has no room, and all are letters: A D S R
    for (size_t i = 0; i < spans.size(); i++) {
        whole = whole && text_width(t.fonts.small, name_of(i)) + t.px(8) <= x_of(spans[i].to_x) - x_of(spans[i].from_x);
    }
    const auto called = [&](size_t i) {
        const std::string is = whole ? name_of(i) : name(i);
        size_t first = 0;
        if (whole || is.empty()) {
            return is;
        }
        next_letter(is.data(), is.size(), first);
        return letter_for(_options.stages[i].id, is.substr(0, first));
    };
    for (size_t i = 0; !tiny && i < spans.size(); i++) {
        const int from = x_of(spans[i].from_x), to = x_of(spans[i].to_x);
        const bool here = shown >= 0 && _meant[static_cast<size_t>(shown)].stage == i;
        const Box place = {from + t.px(2), bounds().h - t.fonts.small.cap - t.px(4), to - from - t.px(4), t.fonts.small.cap};
        paint_part(p, stage_can(i), place, [&] { p.text(t.fonts.small, called(i), place, Align::Center, here ? readable(t.colors().background.on, behind()) : muted); });
    }
}

bool Envelope::stage_can(size_t stage) const
{
    bool any = false, can = false;
    for (int i = 0; i < count(); i++) {
        any = any || _meant[static_cast<size_t>(i)].stage == stage;
        can = can || (_meant[static_cast<size_t>(i)].stage == stage && usable(i));
    }
    return can || !any;
}

int Envelope::nearest(int x, int y) const
{
    int found = -1, best = theme().px(44);
    for (int i = 0; i < stops(); i++) {
        const lv_point_t at = grip(stage_at(i));
        const int away = static_cast<int>(hypotf(static_cast<float>(at.x - x), static_cast<float>(at.y - y)));
        if (away < best) {
            found = i, best = away;
        }
    }
    return found;
}

bool Envelope::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grabbed = nearest(touch.x, touch.y);
        return false;
    }
    if (touch.phase != Touch::Drag || _grabbed < 0 || _grabbed >= stops()) {
        return false;
    }
    const size_t stage = stage_at(_grabbed);
    const int time = part_of(stage, _options.stages[stage].place ? 'p' : 't'), level = level_part(stage);
    const Box box = picture();
    const envelopes::Span span = envelopes::picture_of(_options.stages, times())[stage];
    const size_t timed = static_cast<size_t>(std::count_if(_options.stages.begin(), _options.stages.end(), [](const EnvelopeStage &one) { return !one.lasts(); }));
    if (in_hand() < 0 || place_of(in_hand()) != _grabbed) {
        if (!hold_place(_grabbed)) {
            return true;
        }
    }
    const Ref<Envelope> self(this);
    if (time >= 0 && usable(time)) {
        const float wide = static_cast<float>(touch.x - box.x) / static_cast<float>(LV_MAX(1, box.w)) - span.from_x;
        finger_has(time);
        put(time, envelopes::way_of(_options.stages[stage], times()).under(envelopes::time_share(wide, timed, _options.stages.size() - timed)));
    }
    if (self && has_dial() && level >= 0 && level < count() && stage < _options.stages.size() && level_part(stage) == level && usable(level)) {      // The app may have given it other stages by now
        finger_has(level);
        put(level, static_cast<float>(box.bottom() - touch.y) / static_cast<float>(LV_MAX(1, box.h)));
    }
    return true;
}

void Envelope::tapped(int x, int y)
{
    const int stop = nearest(x, y);
    if (stop < 0) {
        stage()->tapped_beside();
    } else if (enabled()) {
        hold_place(stop);
    }
}

Ref<Envelope> envelope(lv_obj_t *parent, EnvelopeOptions options)
{
    return make_with<Envelope>(parent, std::move(options));
}

// --- Waveform -----------------------------------------------------------------------------------------------------

Waveform::Waveform(lv_obj_t *parent, WaveformOptions options) : Parted(parent, id_or(options.id, options.label, "waveform"), options.label), _options(std::move(options))
{
    _options.length = _options.length > 0 && std::isfinite(_options.length) ? _options.length : 100;
    _options.zoom = std::isfinite(_options.zoom) ? LV_MAX(1.0f, _options.zoom) : 1;
    std::vector<ControlPart> parts;
    std::vector<std::vector<int>> places;
    float before = 0;
    const struct {
        const char *mark, *ending;
        const Maybe &value;
    } all[] = {{"start", "-start", _options.start}, {"loop_from", "-loop-from", _options.loop_from}, {"loop_to", "-loop-to", _options.loop_to}, {"end", "-end", _options.end}};
    for (const auto &[mark, ending, value] : all) {
        if (!value) {
            continue;
        }
        ControlPart one;
        one.ending = ending;
        one.label = word("label_and_part", {{"label", name_or(label(), "waveform")}, {"part", word(std::string("mark_") + mark)}});
        one.way = Travel(0, _options.length, _options.step);
        one.value = before = LV_CLAMP(before, *value, _options.length);         // None begins before the one that it comes after
        one.unit = _options.unit;
        places.push_back({static_cast<int>(parts.size())});
        parts.push_back(std::move(one));
        _marks.push_back(mark);
        _said.push_back(*value);
    }
    set_parts(std::move(parts), std::move(places));
    set_width(_options.width);
    set_touchable(!_marks.empty());
}

void Waveform::set_samples(std::vector<float> samples)
{
    _options.samples = std::move(samples);
    invalidate();
}

void Waveform::set_shape(WaveShape shape)
{
    _options.shape = shape;
    invalidate();
}

void Waveform::set_playhead(Maybe at)
{
    _options.playhead = at;
    invalidate();
}

void Waveform::set_view(float zoom, float view)
{
    _options.zoom = std::isfinite(zoom) ? LV_MAX(1.0f, zoom) : 1;
    _options.view = std::isfinite(view) ? view : 0;
    invalidate();
}

// Each mark where it was said to be, but none before the one that it comes after. So it doesn't matter which was said first
void Waveform::settle()
{
    float before = 0;
    for (int i = 0; i < count(); i++) {
        if (!has_finger(i)) {
            set_part(i, LV_CLAMP(before, _said[static_cast<size_t>(i)], _options.length));
        }
        before = piece(i).value;
    }
}

bool Waveform::set_mark(const std::string &mark, float value)
{
    for (int i = 0; i < count(); i++) {
        if (_marks[static_cast<size_t>(i)] == mark) {
            if (waits(i, [this, mark, value] { set_mark(mark, value); })) {
                return true;
            }
            _said[static_cast<size_t>(i)] = value;
            settle();
            return true;
        }
    }
    return false;
}

Maybe Waveform::mark(const std::string &mark) const
{
    for (int i = 0; i < count(); i++) {
        if (_marks[static_cast<size_t>(i)] == mark) {
            return piece(i).value;
        }
    }
    return {};
}

float Waveform::kept(int index, float value) const
{
    return LV_CLAMP(index > 0 ? piece(index - 1).value : 0.0f, value, index + 1 < count() ? piece(index + 1).value : _options.length);
}

void Waveform::part_changed(int index)
{
    const std::string mark = _marks[static_cast<size_t>(index)];
    _said[static_cast<size_t>(index)] = piece(index).value;
    settle();
    call(_options.on_change, mark, piece(index).value);
}

// What a hand holds is in view, with a little of what is beside it
float Waveform::view() const
{
    const float wide = _options.length / _options.zoom, most = _options.length - wide;
    float from = LV_CLAMP(0.0f, _options.view, most);
    if (const int part = in_hand(); part >= 0 && _options.zoom > 1) {
        const float at = this->piece(part).value;
        from = at < from + wide * 0.1f ? at - wide * 0.1f : at > from + wide * 0.9f ? at - wide * 0.9f : from;
    }
    return LV_CLAMP(0.0f, from, most);
}

std::string Waveform::reads() const
{
    static const char *const shapes[] = {"", "wave_sine", "wave_triangle", "wave_saw", "wave_saw_down", "wave_square"};
    std::vector<std::string> all;
    if (_options.samples.empty() && _options.shape != WaveShape::None) {
        all.push_back(word(shapes[static_cast<int>(_options.shape)]));
    } else if (_options.samples.empty()) {
        all.push_back(word("no_points"));
    }
    for (int i = 0; i < count(); i++) {
        all.push_back(word("name_and_value", {{"name", word("mark_" + _marks[static_cast<size_t>(i)])}, {"value", written(i)}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "waveform")}, {"value", joined(all)}});
}

Extent Waveform::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty() || count()) + picture_height(t, _options.height)};
}

Box Waveform::picture() const
{
    const Theme &t = theme();
    const int top = title_height(t, !label().empty() || count()), side = t.metrics.tiny ? 2 : t.px(10);
    return {side, top, bounds().w - 2 * side, bounds().h - top};
}

int Waveform::x_of(float value) const
{
    const Box box = picture();
    return box.x + to_whole((value - view()) / _options.length * _options.zoom * static_cast<float>(box.w));
}

Box Waveform::stop_box(int stop) const
{
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const Box box = picture();
    const int half = theme().metrics.tiny ? 2 : theme().px(13), x = LV_CLAMP(box.x, x_of(piece(first_in(stop)).value), box.right());
    return {x - half, box.y, 2 * half + 1, box.h};
}

void Waveform::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = picture();
    const uint32_t color = strong(t, _options.tone, behind()), dim = bit ? 0xFFFFFF : past_bar(t, _options.tone, behind());
    const int in_hand = this->in_hand(), shown = in_hand >= 0 ? in_hand : first_in(focused_stop());
    if (box.y) {
        paint_title(p, label(), shown < 0 ? std::string() : word("name_and_value", {{"name", word("mark_" + _marks[static_cast<size_t>(shown)])}, {"value", written(shown)}}), bounds().w, behind(), in_hand >= 0);
    }
    const Maybe loop_from = mark("loop_from"), loop_to = mark("loop_to"), start = mark("start"), end = mark("end");
    const auto inside = [&](int x) { return LV_CLAMP(box.x, x, box.right()); };
    if (loop_from && loop_to && !bit) {                 // What repeats has a ground of its own
        const int from = inside(x_of(*loop_from)), to = inside(x_of(*loop_to));
        p.rect({from, box.y, to - from, box.h}, 0, area_color(t, Tone::Neutral, behind()));
    }
    p.rect({box.x, box.cy(), box.w, 1}, 0, faint(t, behind()));
    const std::vector<float> &samples = _options.samples.empty() && _options.shape != WaveShape::None ? waves::samples_of(_options.shape, 512, LV_CLAMP(0.1f, _options.turns, 64.0f)) : _options.samples;
    if (samples.empty()) {
        p.text(t.fonts.small, word("no_points"), box, Align::Center, readable(t.colors().muted, behind()));
    }
    const int each = tiny ? 1 : LV_MAX(1, t.px(2)), line = tiny ? 1 : LV_MAX(2, t.px(3)), half = (box.h - line) / 2 - (tiny ? 0 : t.px(4));
    const float from = view() / _options.length;
    const std::vector<waves::Column> columns = waves::columns_of(samples, from, from + 1 / _options.zoom, box.w / each);
    for (size_t i = 0; i < columns.size(); i++) {
        const auto y = [&](float value) { return box.cy() - to_whole(LV_CLAMP(-1.0f, value, 1.0f) * static_cast<float>(half)); };
        const int x = box.x + static_cast<int>(i) * each, top = y(columns[i].high), low = y(columns[i].low);
        const bool played = (!start || x >= x_of(*start)) && (!end || x < x_of(*end));
        if (played || !bit || i % 2 == 0) {             // With one bit what isn't played is thinner
            p.rect({x, top - line / 2, each, low - top + line}, 0, played ? color : dim);
        }
    }
    const int thick = tiny ? 1 : LV_MAX(2, t.px(3));
    for (int i = 0; i < count(); i++) {                 // Each with a flag that shows to which side it opens
        const bool opens = _marks[static_cast<size_t>(i)] == "start" || _marks[static_cast<size_t>(i)] == "loop_from", loop = _marks[static_cast<size_t>(i)].rfind("loop", 0) == 0;
        const int x = x_of(piece(i).value);
        if (x < box.x - 1 || x > box.right() + 1) {
            continue;
        }
        const uint32_t ink = bit ? 0xFFFFFF : i == in_hand ? readable(t.colors().focus, behind(), 3) : readable(loop ? t.colors().muted : t.colors().background.on, behind(), 3);
        p.rect({x - thick / 2, box.y, thick, box.h}, 0, ink);
        const int flag = tiny ? 2 : t.px(11), top = loop ? box.bottom() - flag : box.y;
        for (int k = 0; k < flag; k++) {
            const int wide = loop ? k + 1 : flag - k;
            p.rect({opens ? x : x - wide, top + k, wide, 1}, 0, ink);
        }
    }
    if (_options.playhead) {
        const int x = x_of(LV_CLAMP(0.0f, *_options.playhead, _options.length));
        if (x >= box.x && x <= box.right()) {
            p.rect({x - thick / 2, box.y, thick, box.h}, 0, bit ? 0xFFFFFF : readable(t.colors().danger.color, behind(), 3));
        }
    }
}

int Waveform::nearest(int x) const
{
    int found = -1, best = theme().px(30);
    for (int i = 0; i < count(); i++) {
        const int away = LV_ABS(x_of(piece(i).value) - x);
        if (away < best) {
            found = i, best = away;
        }
    }
    return found;
}

bool Waveform::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grabbed = touch.y >= picture().y ? nearest(touch.x) : -1;
        return false;
    }
    if (touch.phase != Touch::Drag || _grabbed < 0 || _grabbed >= count() || (in_hand() != _grabbed && LV_ABS(touch.dy) > LV_ABS(touch.dx))) {
        return false;
    }
    if (in_hand() != _grabbed && !hold_part(_grabbed)) {
        return true;
    }
    const Box box = picture();
    finger_has(_grabbed);
    put(_grabbed, view() + static_cast<float>(touch.x - box.x) / static_cast<float>(LV_MAX(1, box.w)) * _options.length / _options.zoom);
    return true;
}

void Waveform::tapped(int x, int y)
{
    const int part = y >= picture().y ? nearest(x) : -1;
    if (part < 0) {
        stage()->tapped_beside();
    } else if (enabled()) {
        hold_part(part);
    }
}

Ref<Waveform> waveform(lv_obj_t *parent, WaveformOptions options)
{
    return make_with<Waveform>(parent, std::move(options));
}

// --- Scope --------------------------------------------------------------------------------------------------------

Scope::Scope(lv_obj_t *parent, ScopeOptions options) : Component(parent, make_id(options.label).empty() ? "scope" : "", options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void Scope::set(std::vector<float> samples)
{
    _options.samples = std::move(samples);
    invalidate();
}

std::string Scope::reads() const
{
    const series::Summary all = series::summary_of(_options.samples);
    const std::string says = !all.count ? word("no_points") : word("swing", {{"low", number_text(all.low, _options.step)}, {"high", number_text(all.high, _options.step, _options.unit)}});
    return word("label_and_value", {{"label", name_or(label(), "scope")}, {"value", says}});
}

Extent Scope::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty()) + picture_height(t, _options.height)};
}

// A field with lines, on which what is measured is drawn
static void paint_field(Painter &p, const Box &box, int across, int down, uint32_t behind)
{
    const Theme &t = p.theme;
    if (t.metrics.tiny) {
        p.frame(box, 0, 0xFFFFFF, 1);
        return;
    }
    const uint32_t line = faint(t, behind);
    for (int i = 0; i <= across; i++) {
        p.rect({box.x + (box.w - 1) * i / across, box.y, 1, box.h}, 0, line);
    }
    for (int i = 0; i <= down; i++) {
        p.rect({box.x, box.y + (box.h - 1) * i / down, box.w, 1}, 0, line);
    }
}

void Scope::paint(Painter &p)
{
    const Theme &t = theme();
    const int top = title_height(t, !label().empty());
    if (top) {
        paint_title(p, label(), {}, bounds().w, behind());
    }
    const Box box = {0, top, bounds().w, bounds().h - top};
    t.skin.one_bit() ? p.frame(box, 0, 0xFFFFFF, t.metrics.tiny ? 1 : t.stroke()) : paint_field(p, box, 8, 4, behind());
    std::vector<float> samples = _options.samples;
    if (samples.empty()) {
        p.text(t.fonts.small, word("no_points"), box, Align::Center, readable(t.colors().muted, behind()));
        return;
    }
    if (_options.trigger) {
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(waves::first_rise(samples, *_options.trigger)));
    }
    const int each = t.metrics.tiny ? 1 : LV_MAX(1, t.px(2)), line = t.metrics.tiny ? 1 : LV_MAX(2, t.px(4)), room = box.h - line - 2;
    const uint32_t color = strong(t, _options.tone, behind());
    const std::vector<waves::Column> columns = waves::columns_of(samples, 0, 1, box.w / each);
    const auto y = [&](float value) { return box.bottom() - 1 - line / 2 - to_whole(series::share_of(value, _options.min, _options.max) * static_cast<float>(room)); };
    for (size_t i = 0; i < columns.size(); i++) {
        const int high = y(columns[i].high), low = y(columns[i].low);
        p.rect({box.x + static_cast<int>(i) * each, high - line / 2, each, low - high + line}, 0, color);
    }
}

Ref<Scope> scope(lv_obj_t *parent, ScopeOptions options)
{
    return make<Scope>(parent, std::move(options));
}

// --- Spectrum -----------------------------------------------------------------------------------------------------

Spectrum::Spectrum(lv_obj_t *parent, SpectrumOptions options) : Component(parent, make_id(options.label).empty() ? "spectrum" : "", options.label), _options(std::move(options))
{
    _options.low = _options.low > 0 && std::isfinite(_options.low) ? _options.low : 20;
    _options.high = _options.high > _options.low && std::isfinite(_options.high) ? _options.high : _options.low * 1000;
    set_width(_options.width);
}

void Spectrum::set(std::vector<float> levels, std::vector<float> peaks)
{
    _options.levels = std::move(levels);
    _options.peaks = std::move(peaks);
    invalidate();
}

std::string Spectrum::reads() const
{
    size_t highest = 0;
    bool any = false;
    for (size_t i = 0; i < _options.levels.size(); i++) {
        if (std::isfinite(_options.levels[i]) && (!any || _options.levels[i] > _options.levels[highest])) {
            highest = i, any = true;
        }
    }
    const std::string says = !any ? word("no_points") : word("highest_at", {{"value", number_text(_options.levels[highest], _options.step, "dB")}, {"at", hz_text(waves::hz_of(highest, _options.levels.size(), _options.even, _options.low, _options.high))}});
    return word("label_and_value", {{"label", name_or(label(), "spectrum")}, {"value", says}});
}

Extent Spectrum::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty()) + picture_height(t, _options.height) + (t.metrics.tiny ? 0 : t.px(8) + t.fonts.small.cap + 1)};
}

void Spectrum::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int top = title_height(t, !label().empty());
    if (top) {
        paint_title(p, label(), {}, bounds().w, behind());
    }
    const Box box = {0, top, bounds().w, bounds().h - top - (tiny ? 0 : t.px(8) + t.fonts.small.cap + 1)};
    const Travel way(_options.low, _options.high, 1, ScaleKind::Log);
    const uint32_t grid = faint(t, behind()), muted = readable(t.colors().muted, behind()), color = strong(t, _options.tone, behind());
    int end = -t.px(10);
    for (double hz = 10; hz <= static_cast<double>(_options.high) * 1.001; hz *= 10) {
        if (hz < static_cast<double>(_options.low) * 0.999) {
            continue;
        }
        const int x = box.x + to_whole(way.share(static_cast<float>(hz)) * static_cast<float>(box.w - 1));
        p.rect({x, box.y, 1, box.h}, 0, grid);
        const std::string says = hz < 1000 ? number_text(static_cast<float>(hz), 1) : number_text(static_cast<float>(hz / 1000), 1) + "k";
        const int wide = text_width(t.fonts.small, says) + 1, left = LV_CLAMP(0, x - wide / 2, bounds().w - wide);
        if (!tiny && left > end + t.px(8)) {
            p.text(t.fonts.small, says, {left, bounds().h - t.fonts.small.cap - 1, wide, t.fonts.small.cap}, Align::Center, muted);
            end = left + wide;
        }
    }
    p.rect({box.x, box.bottom() - 1, box.w, tiny ? 1 : t.stroke()}, 0, grid);
    if (_options.levels.empty()) {
        p.text(t.fonts.small, word("no_points"), box, Align::Center, muted);
        return;
    }
    const int each = tiny ? 1 : LV_MAX(1, t.px(3)), line = tiny ? 1 : LV_MAX(2, t.px(3));
    const auto y = [&](float value) { return box.bottom() - 1 - to_whole(series::share_of(value, _options.min, _options.max) * static_cast<float>(box.h - line - 1)); };
    const std::vector<waves::Column> levels = waves::spectrum_of(_options.levels, _options.even, _options.low, _options.high, box.w / each), peaks = waves::spectrum_of(_options.peaks, _options.even, _options.low, _options.high, box.w / each);
    int before = -1;
    for (size_t i = 0; i < levels.size(); i++) {
        const int x = box.x + static_cast<int>(i) * each, now = y(levels[i].high), from = before < 0 ? now : LV_MIN(before, now), to = before < 0 ? now : LV_MAX(before, now);
        if (!bit) {
            p.rect({x, now, each, box.bottom() - 1 - now}, 0, area_color(t, _options.tone, behind()));
        }
        p.rect({x, from - line / 2, each, to - from + line}, 0, color);
        before = now;
        if (i < peaks.size() && (!bit || i % 3 == 0)) {
            p.rect({x, y(peaks[i].high) - line / 2, each, LV_MAX(1, line / 2)}, 0, bit ? 0xFFFFFF : muted);
        }
    }
}

Ref<Spectrum> spectrum(lv_obj_t *parent, SpectrumOptions options)
{
    return make<Spectrum>(parent, std::move(options));
}

} // namespace arx
