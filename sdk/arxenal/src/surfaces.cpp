#include "../surfaces.hpp"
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

static bool among(const std::vector<int> &notes, int note)
{
    return std::any_of(notes.begin(), notes.end(), [&](int one) { return ((one % 12) + 12) % 12 == ((note % 12) + 12) % 12; });
}

static float share(float number)
{
    return std::isfinite(number) ? LV_CLAMP(0.0f, number, 1.0f) : 0;
}

static Maybe share(Maybe number)                 // What isn't a number isn't known
{
    return number && std::isfinite(*number) ? Maybe(LV_CLAMP(0.0f, *number, 1.0f)) : Maybe();
}

static bool same(const Maybe &a, const Maybe &b)
{
    return a.has_value() == b.has_value() && (!a || *a == *b);
}

static Finger finger_at(int x, int y, const Box &box)
{
    Finger one;
    one.id = ONLY_FINGER;
    one.x = static_cast<float>(x - box.x) / static_cast<float>(LV_MAX(1, box.w)), one.y = static_cast<float>(box.bottom() - 1 - y) / static_cast<float>(LV_MAX(1, box.h));
    return one;
}

// Under a finger: larger and stronger the harder it is pressed. A ring of one size where nobody says how hard
static void paint_press(Painter &p, int x, int y, const Maybe &pressure, uint32_t color, uint32_t ground)
{
    const Theme &t = p.theme;
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int least = tiny ? 2 : t.px(16), most = tiny ? 6 : t.px(46), line = tiny ? 1 : LV_MAX(2, t.px(4));
    if (!pressure) {
        const int radius = tiny ? 4 : t.px(28);
        p.disc(x, y, radius + (bit ? 1 : 0), ground);
        p.circle(x, y, radius, line, color);
        return;
    }
    const int radius = least + to_whole(static_cast<float>(most - least) * *pressure);
    p.disc(x, y, radius + (tiny ? 1 : line), ground);
    p.disc(x, y, radius, bit ? color : mix(ground, color, 45 + to_whole(*pressure * 55)));
    p.circle(x, y, radius, line, color);
}

// --- NoteLanes ----------------------------------------------------------------------------------------------------

NoteLanes::NoteLanes(lv_obj_t *parent, NoteLanesOptions options) : Component(parent, id_or({}, options.label, "lanes"), options.label), _options(std::move(options)), _board(_options.from, _options.to)
{
    _options.shows = std::isfinite(_options.shows) && _options.shows > 0 ? _options.shows : 4;
    _options.time = std::isfinite(_options.time) ? _options.time : 0;
    name_them();
    set_width(_options.width);
}

void NoteLanes::name_them()
{
    std::vector<std::string> ids, none;
    int count = 0;
    for (const LaneNote &one : _options.notes) {
        ids.push_back(one.id.empty() ? "note-" + std::to_string(++count) : one.id), none.push_back({});
    }
    give_ids(ids, none);
    for (size_t i = 0; i < ids.size(); i++) {
        LaneNote &one = _options.notes[i];
        one.id = ids[i];
        one.at = std::isfinite(one.at) ? one.at : 0, one.length = std::isfinite(one.length) ? LV_MAX(0.0f, one.length) : 0;
    }
}

void NoteLanes::set_notes(std::vector<LaneNote> notes)
{
    _options.notes = std::move(notes);
    name_them();
    invalidate();
    changed();
}

void NoteLanes::set_time(float time)
{
    if (std::isfinite(time) && time != _options.time) {
        _options.time = time;
        invalidate();
    }
}

bool NoteLanes::set_state(const std::string &id, LaneState state)
{
    for (LaneNote &one : _options.notes) {
        if (one.id == id) {
            one.state = state;
            invalidate();
            return true;
        }
    }
    return false;
}

void NoteLanes::set_octave(int octave)
{
    _options.octave = LV_CLAMP(-10, octave, 10);
    invalidate();
}

std::string NoteLanes::name(const LaneNote &one) const
{
    const std::string note = note_text(one.note, _options.middle_c, _options.flats);
    return one.hand == LaneHand::None ? note : word(one.hand == LaneHand::Left ? "hand_left" : "hand_right", {{"note", note}});
}

// As few digits as say it
static std::string short_number(float number)
{
    for (const float step : {1.0f, 0.1f}) {
        if (std::fabs(units::rounded(number, step) - number) < 0.005f) {
            return number_text(number, step);
        }
    }
    return number_text(number, 0.01f);
}

// What is due, and what comes after now. Those that begin together are one
std::string NoteLanes::reads() const
{
    std::vector<std::string> due, next;
    float when = INFINITY;
    for (const LaneNote &one : _options.notes) {
        if (one.state == LaneState::Due) {
            due.push_back(name(one));
        } else if (one.state == LaneState::Waiting && one.at > _options.time) {
            when = LV_MIN(when, one.at);
        }
    }
    for (const LaneNote &one : _options.notes) {
        if (one.state == LaneState::Waiting && one.at == when) {
            next.push_back(name(one));
        }
    }
    std::vector<std::string> all;
    if (!due.empty()) {
        all.push_back(word("lanes_now", {{"notes", joined(due)}}));
    }
    all.push_back(next.empty() ? word("lanes_over") : word("lanes_then", {{"notes", joined(next)}, {"n", short_number(when - _options.time)}}));
    return word("label_and_value", {{"label", name_or(label(), "lanes")}, {"value", joined(all)}});
}

Extent NoteLanes::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty()) + (_options.height > 0 ? _options.height : sizes::ROLL.of(t))};
}

Box NoteLanes::plot() const
{
    const int top = title_height(theme(), !label().empty());
    return {0, top, bounds().w, bounds().h - top};
}

int NoteLanes::y_of(float at) const
{
    const Box box = plot();
    return box.bottom() - to_whole(LV_CLAMP(-1000.0f, (at - _options.time) / _options.shows, 1000.0f) * static_cast<float>(box.h));
}

Box NoteLanes::note_box(size_t index) const
{
    if (index >= _options.notes.size()) {
        return {};
    }
    const LaneNote &one = _options.notes[index];
    const int note = one.note - 12 * _options.octave;
    const Box box = plot(), key = key_box(theme(), _board, box, LV_CLAMP(_board.from(), note, _board.to()));
    const int top = LV_MAX(box.y, y_of(one.at + one.length)), low = LV_MIN(box.bottom(), y_of(one.at));
    const bool seen = note >= _board.from() && note <= _board.to() && low > top;
    const int gap = theme().metrics.tiny || musical::is_black(note) ? 0 : LV_MAX(1, theme().px(2));
    return {key.x, top, LV_MAX(1, key.w - gap), seen ? LV_MAX(1, low - top - (theme().metrics.tiny ? 0 : 1)) : 0};
}

void NoteLanes::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = plot();
    if (box.y) {
        paint_title(p, label(), {}, bounds().w, behind());
    }
    const uint32_t line = bit ? 0xFFFFFF : dividing_line(t, behind()), ground = bit ? behind() : lightly_pressed(t, behind());
    p.rect(box, 0, ground);
    for (int note = _board.from(); note <= _board.to(); note++) {       // A lane for each. Those of the black keys are the darker ones
        Box lane = key_box(t, _board, box, note);
        lane.h = box.h;
        if (musical::is_black(note) && !bit) {
            p.rect(lane, 0, behind());
        } else if (!musical::is_black(note) && note > _board.from() && (((note % 12) + 12) % 12 == 0 || (!tiny && !bit))) {
            p.rect({lane.x, lane.y, 1, lane.h}, 0, line);
        }
    }
    for (int i = 0; _options.bar > 0 && i < 64; i++) {                  // As many as are in view
        const float first = std::ceil(_options.time / static_cast<float>(_options.bar)), at = (first + static_cast<float>(i)) * static_cast<float>(_options.bar);
        const int y = y_of(at);
        if (y < box.y) {
            break;
        }
        p.rect({box.x, LV_MIN(y, box.bottom() - 1), box.w, 1}, 0, bit ? 0xFFFFFF : readable(t.colors().outline, ground, 2));
    }
    for (const bool black : {false, true}) {
        for (size_t i = 0; i < _options.notes.size(); i++) {
            const LaneNote &one = _options.notes[i];
            const Box where = note_box(i);
            if (musical::is_black(one.note) != black || !where.h) {
                continue;
            }
            const uint32_t color = bit ? 0xFFFFFF : readable(one.color ? *one.color : tone_color(t, one.hand == LaneHand::Left ? _options.left_tone : _options.tone), ground, 3);
            const int radius = tiny ? 0 : LV_MIN(t.px(6), LV_MIN(where.w, where.h) / 3), thick = tiny ? 1 : LV_MAX(2, t.px(3));
            if (bit) {
                p.rect({where.x - 1, where.y - 1, where.w + 2, where.h + 2}, 0, 0);
            }
            const uint32_t fill = one.state == LaneState::Missed ? ground : bit || one.state != LaneState::Hit ? (black && !bit ? mix(color, 0, 18) : color) : readable(t.colors().background.on, ground, 3);
            p.rect(where, radius, fill);
            if (one.state == LaneState::Missed) {                       // Only its edge is left
                p.frame(where, radius, color, thick);
            } else if (one.state == LaneState::Due) {                   // Around it a line in the colour of the focus, with room between
                p.frame(where.inset(-thick), radius + thick, bit ? 0 : ground, thick);
                p.frame(where.inset(-2 * thick), radius + 2 * thick, bit ? 0xFFFFFF : readable(t.colors().focus, ground, 3), thick);
            }
            const uint32_t ink = one.state == LaneState::Missed ? color : bit ? 0 : readable(t.colors().background.on, fill);
            if (one.state == LaneState::Hit && where.h >= (tiny ? 5 : t.px(18)) && where.w >= (tiny ? 5 : t.px(14))) {
                p.icon(icons::check, where.cx(), where.cy(), LV_MIN(where.w, tiny ? 7 : t.px(20)), ink, 1.3f);
            } else if (one.hand != LaneHand::None && !tiny && where.h >= t.fonts.small.cap + t.px(6)) {        // A letter, as a colour alone isn't enough
                const std::string letter = word(one.hand == LaneHand::Left ? "hand_left_short" : "hand_right_short");
                if (text_width(t.fonts.small, letter) + 2 <= where.w) {
                    p.text(t.fonts.small, letter, {where.x, where.bottom() - t.fonts.small.cap - t.px(4), where.w, t.fonts.small.cap}, Align::Center, ink);
                }
            }
        }
    }
    p.rect({box.x, box.bottom() - (tiny ? 1 : LV_MAX(2, t.px(3))), box.w, tiny ? 1 : LV_MAX(2, t.px(3))}, 0, bit ? 0xFFFFFF : readable(t.colors().focus, behind(), 3));     // Now
}

Ref<NoteLanes> note_lanes(lv_obj_t *parent, NoteLanesOptions options)
{
    return make<NoteLanes>(parent, std::move(options));
}

// --- MpeKeys ------------------------------------------------------------------------------------------------------

MpeKeys::MpeKeys(lv_obj_t *parent, MpeKeysOptions options)
    : Parted(parent, id_or(options.id, options.label, "keys"), options.label), _options(std::move(options)), _board(_options.from, _options.to),
      _channels(musical::mpe::members_of(_options.upper ? musical::mpe::Zones{0, _options.members} : musical::mpe::Zones{_options.members, 0}, _options.upper ? musical::mpe::Zone::Upper : musical::mpe::Zone::Lower))
{
    _options.velocity = LV_CLAMP(1, _options.velocity, 127);
    _options.bend_range = LV_CLAMP(0, _options.bend_range, musical::mpe::MOST_BEND);
    _options.most_octave = LV_MAX(_options.least_octave, _options.most_octave);
    _options.octave = LV_CLAMP(_options.least_octave, _options.octave, _options.most_octave);
    std::vector<ControlPart> parts;
    if (_options.most_octave > _options.least_octave) {
        parts.push_back(octave_part(name_or(label(), "keys"), _options.octave, _options.least_octave, _options.most_octave));
    }
    set_parts(parts, parts.empty() ? std::vector<std::vector<int>>() : std::vector<std::vector<int>>{{0}});
    set_width(_options.width);
    set_touchable(true);
}

int MpeKeys::at(int finger) const
{
    for (size_t i = 0; i < _down.size(); i++) {
        if (_down[i].is.finger == finger) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<MpeNote> MpeKeys::sounding() const
{
    std::vector<MpeNote> all;
    for (const Down &one : _down) {
        all.push_back(one.is);
    }
    return all;
}

void MpeKeys::finger_down(const Finger &finger)
{
    const Ref<MpeKeys> self(this);
    if (const int before = at(finger.id); before >= 0) {        // It went up somewhere, and nobody said so
        end(before, {});
    }
    if (!self || !stage()->usable(*this) || at(finger.id) >= 0) {
        return;
    }
    const int key = _board.under(finger.x, finger.y);
    if (key < 0 || !there_is(key)) {
        return;
    }
    Down one;
    one.key = key, one.x = one.now_x = finger.x, one.up = one.now_up = finger.y;
    one.is.finger = finger.id;
    one.is.note = note_of(key);
    one.is.channel = _channels.take(one.is.note);
    const Maybe speed = share(finger.speed);
    one.is.velocity = speed ? LV_MAX(1, musical::mpe::in_seven(*speed)) : _options.velocity;
    one.is.slide = musical::mpe::slide_at(finger.y, finger.y, _options.relative_slide);
    one.is.pressure = share(finger.pressure);
    _down.push_back(one);
    invalidate();
    const MpeNote is = one.is;
    call(_options.on_start, is);
}

void MpeKeys::finger_move(const Finger &finger)
{
    const int index = at(finger.id);
    if (index < 0 || !std::isfinite(finger.x) || !std::isfinite(finger.y)) {
        return;
    }
    if (!stage()->usable(*this)) {
        end_all();
        return;
    }
    Down &one = _down[static_cast<size_t>(index)];
    const MpeNote before = one.is;
    const float range = static_cast<float>(_options.bend_range);
    one.now_x = LV_CLAMP(0.0f, finger.x, 1.0f), one.now_up = LV_CLAMP(0.0f, finger.y, 1.0f);
    one.is.bend = LV_CLAMP(-range, musical::mpe::bend_at(_board, one.key, one.x, finger.x), range);
    one.is.slide = musical::mpe::slide_at(one.up, finger.y, _options.relative_slide);
    one.is.pressure = share(finger.pressure);
    if (one.is.bend != before.bend || one.is.slide != before.slide || !same(one.is.pressure, before.pressure)) {
        invalidate();
        const MpeNote is = one.is;
        call(_options.on_move, is);
    }
}

void MpeKeys::finger_up(int finger, Maybe speed)
{
    if (const int index = at(finger); index >= 0) {
        end(index, speed);
    }
}

void MpeKeys::end(int index, Maybe speed)
{
    MpeNote is = _down[static_cast<size_t>(index)].is;
    speed = share(speed);
    is.lift = speed ? musical::mpe::in_seven(*speed) : musical::mpe::MIDDLE;
    _down.erase(_down.begin() + index);
    _channels.give_back(is.channel, is.note);
    invalidate();
    call(_options.on_end, is);
}

void MpeKeys::end_all()
{
    const Ref<MpeKeys> self(this);
    for (size_t left = _down.size(); self && left > 0 && !_down.empty(); left--) {      // One that begins in between, in a callback, isn't meant
        end(0, {});
    }
}

std::function<void()> MpeKeys::owes()
{
    if (_down.empty() || !_options.on_end) {
        return {};
    }
    return [told = _options.on_end, all = sounding()] {
        for (const MpeNote &one : all) {
            told(one);
        }
    };
}

void MpeKeys::set_held(std::vector<int> notes)
{
    _options.held = std::move(notes);
    invalidate();
}

void MpeKeys::set_highlight(std::vector<int> notes)
{
    _options.highlight = std::move(notes);
    invalidate();
}

void MpeKeys::set_octave(int octave)
{
    if (places()) {
        set_part(0, static_cast<float>(octave));
        _options.octave = static_cast<int>(piece(0).value);
        invalidate();
    }
}

void MpeKeys::part_changed(int)
{
    _options.octave = static_cast<int>(piece(0).value);
    call(_options.on_octave, _options.octave);
}

std::string MpeKeys::part_says(int, float value) const
{
    const int by = 12 * static_cast<int>(value);
    const auto end = [&](int note) { return note_text(LV_CLAMP(0, note + by, musical::NOTES - 1), _options.middle_c, _options.flats); };
    return word("low_to_high", {{"low", end(_board.from())}, {"high", end(_board.to())}});
}

std::string MpeKeys::reads() const
{
    std::vector<std::string> all = {part_says(0, static_cast<float>(_options.octave))}, notes;
    for (int note = 0; note < musical::NOTES; note++) {
        if (std::find(_options.held.begin(), _options.held.end(), note) != _options.held.end()) {
            notes.push_back(note_text(note, _options.middle_c, _options.flats));
        }
    }
    for (const Down &one : _down) {
        const std::string name = note_text(one.is.note, _options.middle_c, _options.flats);
        const float bend = units::rounded(one.is.bend, 0.1f);
        notes.push_back(bend == 0 ? name : word("name_and_value", {{"name", name}, {"value", (bend > 0 ? "+" : "") + number_text(bend, 0.1f)}}));
    }
    if (!notes.empty()) {
        all.push_back(word("name_and_value", {{"name", word("held")}, {"value", joined(notes)}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "keys")}, {"value", joined(all)}});
}

Extent MpeKeys::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty() || places()) + (_options.height > 0 ? _options.height : sizes::KEYBED.of(t))};
}

Box MpeKeys::surface() const
{
    const int top = title_height(theme(), !label().empty() || places());
    return {0, top, bounds().w, bounds().h - top};
}

Box MpeKeys::stop_box(int stop) const
{
    if (stop < places()) {
        return octave_box(theme(), part_says(0, static_cast<float>(_options.octave)), bounds().w);
    }
    return stop < stops() ? key_box(theme(), _board, surface(), _board.from() + stop - places()) : Box{0, 0, 1, 1};
}

void MpeKeys::pushed(bool down)
{
    const Ref<MpeKeys> self(this);
    finger_up(DIAL_FINGER);
    if (self && down) {
        const int key = _board.from() + stage()->focused_stop() - places();
        Finger one;
        one.id = DIAL_FINGER, one.x = _board.middle(key), one.y = musical::is_black(key) ? 0.7f : 0.2f;
        finger_down(one);
    }
}

void MpeKeys::turned(int steps)
{
    const int index = at(DIAL_FINGER);
    if (index < 0) {
        Parted::turned(steps);
        return;
    }
    Down &one = _down[static_cast<size_t>(index)];
    const float range = static_cast<float>(_options.bend_range), before = one.is.bend;
    one.is.bend = LV_CLAMP(-range, units::rounded(before + static_cast<float>(LV_CLAMP(-1000, steps, 1000)) * DIALED, DIALED), range);
    if (one.is.bend != before) {
        const float to = static_cast<float>(one.key) + one.is.bend;             // Where that is, to draw it there
        const int low = static_cast<int>(std::floor(to));
        one.now_x = LV_CLAMP(0.0f, _board.middle(low) + (to - static_cast<float>(low)) * (_board.middle(low + 1) - _board.middle(low)), 1.0f);
        invalidate();
        const MpeNote is = one.is;
        call(_options.on_move, is);
    }
}

void MpeKeys::activate(int stop)
{
    if (stop < places()) {
        Parted::activate(stop);
        return;
    }
    const Ref<MpeKeys> self(this);
    pushed(true);
    if (self) {
        finger_up(DIAL_FINGER);
    }
}

bool MpeKeys::touch(const Touch &touch)
{
    if (touch.phase == Touch::Up || touch.phase == Touch::Cancel) {
        if (at(ONLY_FINGER) >= 0) {
            stage()->keep_down(*this, false);
            finger_up(ONLY_FINGER);
        }
        return false;
    }
    const Finger one = finger_at(touch.x, touch.y, surface());
    if (touch.phase == Touch::Down) {
        const int key = _board.under(one.x, one.y);
        if (key < 0 || !stage()->keep_down(*this, true)) {
            return false;
        }
        const Ref<MpeKeys> self(this);
        finger_down(one);
        return self && at(ONLY_FINGER) >= 0;
    }
    if (at(ONLY_FINGER) < 0) {
        return false;
    }
    finger_move(one);
    return true;
}

void MpeKeys::tapped(int x, int y)
{
    const Finger one = finger_at(x, y, surface());
    const int key = _board.under(one.x, one.y);
    if (!enabled()) {
        return;
    }
    if (key >= 0) {
        take_dial(places() + key - _board.from());                          // It has sounded already
    } else if (places() && stop_box(0).contains(x, y)) {
        if (hold_part(0)) {
            put(0, piece(0).value + (x < stop_box(0).cx() ? -1.0f : 1.0f));
        }
    } else {
        stage()->tapped_beside();
    }
}

void MpeKeys::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const KeyColors look = key_colors(t, behind());
    const Box box = surface();
    if (box.y) {
        paint_title(p, label(), {}, bounds().w - (places() ? stop_box(0).w : 0), behind());
    }
    if (places()) {
        paint_octave(p, stop_box(0), part_says(0, static_cast<float>(_options.octave)), piece(0).value > piece(0).way.min(), piece(0).value < piece(0).way.max(), in_hand() == 0, behind());
    }
    // One piece, and the keys only as a guide on it: a line between two white ones that fades towards the player, and a hollow where a black one is
    p.rect(box, tiny ? 0 : t.px(10), look.white);
    const uint32_t guide = bit ? 0 : mix(look.white, look.black, 26);
    const auto down = [&](int note) { return std::find(_options.held.begin(), _options.held.end(), note) != _options.held.end() || std::any_of(_down.begin(), _down.end(), [&](const Down &one) { return one.is.note == note; }); };
    for (const bool black : {false, true}) {
        for (int note = _board.from(); note <= _board.to(); note++) {
            if (musical::is_black(note) != black) {
                continue;
            }
            const Box key = key_box(t, _board, box, note);
            const bool is_down = down(note_of(note)), there = there_is(note);
            const int radius = tiny ? 0 : t.px(6);
            if (black) {
                const uint32_t fill = bit ? 0 : !there ? look.gone_black : is_down ? look.down : mix(look.white, look.black, 82);
                p.rect({key.x, key.y, key.w, key.h}, tiny ? 0 : LV_MIN(key.w / 2, t.px(10)), fill);
                if (bit && is_down) {
                    p.rect(key.inset(1, 2), 0, 0xFFFFFF);
                }
            } else {
                if (!bit && (!there || is_down)) {
                    p.rect({key.x, key.y, key.w, key.h}, radius, !there ? look.gone_white : mix(look.white, look.down, 45));
                }
                if (note > _board.from()) {
                    const int thick = tiny ? 1 : LV_MAX(1, t.px(2));
                    p.rect({key.x - thick / 2, key.y, thick, key.h * 85 / 100}, 0, guide);
                }
            }
            if (there && among(_options.highlight, note_of(note))) {
                const int dot = tiny ? 1 : LV_MIN(t.px(6), key.w / 3);
                p.disc(key.cx(), key.bottom() - (black ? 3 * dot : t.fonts.small.cap + (tiny ? 2 : t.px(18))), dot, bit ? (black ? 0xFFFFFF : 0) : black ? look.mark_black : look.mark_white);
            }
            if (!tiny && !black && there && (_options.names == KeyNames::All || (_options.names == KeyNames::C && ((note_of(note) % 12) + 12) % 12 == 0))) {
                const std::string name = note_text(note_of(note), _options.middle_c, _options.flats);
                p.text(t.fonts.small, name, {key.x - t.px(10), key.bottom() - t.fonts.small.cap - t.px(10), key.w + t.px(20), t.fonts.small.cap}, Align::Center, look.ink_white);
            }
        }
    }
    const auto x_of = [&](float x) { return box.x + to_whole(x * static_cast<float>(box.w)); };
    for (const Down &one : _down) {                     // Where each finger came down, how far it has gone, and how hard it is
        const int from = x_of(one.x), x = x_of(one.now_x), y = LV_CLAMP(box.y, box.bottom() - to_whole(one.now_up * static_cast<float>(box.h)), box.bottom()), line = tiny ? 1 : LV_MAX(2, t.px(5));
        const uint32_t color = bit ? 0 : readable(tone_color(t, Tone::Primary), look.white, 3);
        if (LV_ABS(x - from) > line) {
            p.line(from, y, x, y, line, color);
            p.rect({from - line / 2, y - 2 * line, line, 4 * line}, 0, color);
        }
        paint_press(p, x, y, one.is.pressure, color, look.white);
    }
}

Ref<MpeKeys> mpe_keys(lv_obj_t *parent, MpeKeysOptions options)
{
    return make_with<MpeKeys>(parent, std::move(options));
}

// --- XyField ------------------------------------------------------------------------------------------------------

XyField::XyField(lv_obj_t *parent, XyFieldOptions options) : Parted(parent, id_or(options.id, options.label, "xy"), options.label), _options(std::move(options))
{
    give_ids(_options.targets);
    settle_axes();
    build();
    set_width(_options.width);
    set_touchable(true);
}

XyTarget *XyField::find_target(const std::string &id)
{
    for (XyTarget &one : _options.targets) {
        if (one.id == id) {
            return &one;
        }
    }
    return nullptr;
}

const XyTarget *XyField::find_target(const std::string &id) const
{
    return const_cast<XyField *>(this)->find_target(id);
}

void XyField::settle_axes()
{
    for (const bool second : {false, true}) {
        std::string &mine = axis(second);
        const std::string &other = axis(!second);
        if (find_target(mine) && !(second && mine == other)) {
            continue;
        }
        mine.clear();
        for (const XyTarget &one : _options.targets) {
            if (one.id != other && mine.empty()) {
                mine = one.id;
            }
        }
    }
}

// Its two ranges are always there, also without anything to be for: a place that comes and goes would move what is after it
void XyField::build()
{
    std::vector<ControlPart> parts;
    for (const bool second : {false, true}) {
        XyTarget none;
        XyTarget *target = find_target(axis(second));
        XyTarget &is = target ? *target : none;
        ControlPart one;
        one.ending = second ? "-y" : "-x";
        one.label = word("label_and_part", {{"label", name_or(label(), "xy_field")}, {"part", target ? name_of_target(is) : word(second ? "part_y" : "part_x")}});
        one.enabled = target;
        one.way = Travel(is.min, is.max, is.step, is.scale, is.steps, is.marks);
        is.value = within(one.way.min(), is.value, one.way.max(), one.way.min());
        one.value = is.value;
        one.unit = is.unit;
        one.says = is.says;
        one.name = target ? is.id : "";
        one.sprung = _options.sprung;
        one.standard = !is.default_value && one.sprung ? Maybe(within(one.way.min(), 0, one.way.max(), one.way.min())) : is.default_value;
        parts.push_back(std::move(one));
    }
    set_parts(std::move(parts), {{0, 1}});
}

void XyField::restyled()
{
    if (!_options.can_choose || _choosers[0]) {
        return;
    }
    show_overflow(obj());
    for (const bool second : {false, true}) {
        SelectOptions one;
        one.id = id() + (second ? "-y-target" : "-x-target");
        one.label = word(second ? "part_y" : "part_x");
        one.choices = choices();
        one.width = 1;                                  // measure() says it
        one.on_change = [this, second](int index) { picked(second, index); };
        _choosers[second] = select(obj(), std::move(one));
        _choosers[second]->call_it(label().empty() ? "" : word("label_and_part", {{"label", label()}, {"part", word(second ? "part_y" : "part_x")}}));
    }
    show_choosers();
    enabled_changed();
}

void XyField::show_choosers()
{
    for (const bool second : {false, true}) {
        if (const Ref<Select> &one = _choosers[second]) {
            for (size_t i = 0; i < _options.targets.size(); i++) {
                if (_options.targets[i].id == axis(second)) {
                    one->choose(static_cast<int>(i));
                }
            }
        }
    }
}

void XyField::enabled_changed()
{
    for (const Ref<Select> &one : _choosers) {
        if (one) {
            one->set_enabled(enabled(), why_disabled());
        }
    }
}

void XyField::picked(bool second, int index)
{
    const std::string before = axis(second), &wanted = _options.targets[static_cast<size_t>(index)].id;
    if (wanted == before) {
        return;
    }
    const bool swaps = axis(!second) == wanted;
    const std::string mine = wanted, other = swaps ? before : axis(!second);
    if (choose(second ? other : mine, second ? mine : other)) {
        call(_options.on_choose, _options.x, _options.y);
    } else {
        show_choosers();                                // It is what it was
    }
}

bool XyField::choose(const std::string &x, const std::string &y)
{
    if (!find_target(x) || !find_target(y) || x == y) {
        return false;
    }
    _options.x = x, _options.y = y;
    build();                                            // The puck is where these values are
    show_choosers();
    invalidate();
    changed();
    return true;
}

bool XyField::set(const std::string &target, float value)
{
    XyTarget *one = find_target(target);
    if (!one) {
        return false;
    }
    for (const bool second : {false, true}) {
        if (axis(second) == target) {
            if (waits(second, [this, target, value] { set(target, value); })) {
                return true;
            }
            set_part(second, value);
            one->value = piece(second).value;
            return true;
        }
    }
    const Travel way(one->min, one->max, one->step, one->scale, one->steps, one->marks);
    one->value = within(way.min(), value, way.max(), one->value);
    return true;
}

bool XyField::set_says(const std::string &target, Says says)
{
    XyTarget *one = find_target(target);
    if (!one) {
        return false;
    }
    one->says = std::move(says);
    for (const bool second : {false, true}) {
        if (axis(second) == target) {
            piece(second).says = one->says;
        }
    }
    invalidate();
    changed();
    return true;
}

Maybe XyField::value(const std::string &target) const
{
    const XyTarget *one = find_target(target);
    return one ? Maybe(one->value) : Maybe();
}

void XyField::set_targets(std::vector<XyTarget> targets, const std::string &x, const std::string &y)
{
    give_ids(targets);
    const Maybe had[] = {has_finger(0) ? Maybe(piece(0).value) : Maybe(), has_finger(1) ? Maybe(piece(1).value) : Maybe()};
    const std::string were[] = {axis(false), axis(true)};
    _options.targets = std::move(targets);
    _options.x = x, _options.y = y;
    settle_axes();
    build();
    for (const bool second : {false, true}) {           // What a finger has stays where that is, and what these say of it waits
        if (XyTarget *one = find_target(axis(second)); one && had[second] && axis(second) == were[second]) {
            waits(second, [this, id = one->id, said = one->value] { set(id, said); });
            set_part(second, *had[second]);
            one->value = piece(second).value;
        }
    }
    for (const Ref<Select> &one : _choosers) {
        if (one) {
            one->set_choices(choices());
        }
    }
    show_choosers();
    invalidate();
    changed();
}

std::vector<Choice> XyField::choices() const
{
    std::vector<Choice> all;
    for (const XyTarget &one : _options.targets) {
        all.push_back({one.id, name_of_target(one)});
    }
    return all;
}

void XyField::parts_renamed()
{
    for (const bool second : {false, true}) {
        if (const XyTarget *one = find_target(axis(second))) {
            piece(second).label = word("label_and_part", {{"label", name_or(label(), "xy_field")}, {"part", name_of_target(*one)}});
        }
        if (_choosers[second]) {
            _choosers[second]->set_choices(choices());
        }
    }
    show_choosers();
}

void XyField::part_changed(int part)
{
    if (XyTarget *one = find_target(axis(part == 1))) {
        one->value = piece(part).value;
        call(_options.on_change, one->id, one->value);
    }
}

void XyField::nudge(int x, int y)
{
    const Ref<XyField> self(this);
    if (x && usable(0)) {
        put(0, piece(0).way.moved(piece(0).value, x));
    }
    if (self && y && usable(1)) {
        put(1, piece(1).way.moved(piece(1).value, y));
    }
}

float XyField::rest(int part) const
{
    const ControlPart &one = piece(part);
    return within(one.way.min(), one.standard.value_or(0), one.way.max(), one.way.min());
}

void XyField::let_go()
{
    const Ref<XyField> self(this);
    for (const int part : {0, 1}) {
        if (_options.sprung && self && usable(part)) {
            land(part, rest(part));
        }
    }
}

int XyField::choosers_height() const
{
    return _options.can_choose ? theme().control(Size::Medium) + (theme().metrics.tiny ? 1 : theme().px(16)) : 0;
}

Extent XyField::measure(int width)
{
    const Theme &t = theme();
    const int size = _options.size > 0 ? _options.size : sizes::PAD.of(t), gap = t.metrics.tiny ? 2 : t.px(10);
    width = width == NATURAL ? LV_MIN(size, t.metrics.column()) : width;
    const int high = title_height(t, true) + LV_MIN(size, LV_MAX(width, t.metrics.tiny ? size : 0));
    if (_choosers[0] && _choosers[1] && _choosers[0]->obj() && _choosers[1]->obj()) {
        const int each = (width - gap) / 2;
        for (const int i : {0, 1}) {
            _choosers[i]->set_width(each);
            lv_obj_set_pos(_choosers[i]->obj(), i * (width - each), high + choosers_height() - t.control(Size::Medium));
        }
    }
    return {width, high + choosers_height()};
}

Box XyField::field() const
{
    const int top = title_height(theme(), true), high = bounds().h - top - choosers_height();
    return {0, top, bounds().w, high};
}

Box XyField::inner() const
{
    return field().inset(theme().metrics.tiny ? 4 : theme().px(20));
}

Box XyField::stop_box(int) const
{
    return field();
}

lv_point_t XyField::puck() const
{
    const Box in = inner();
    return {in.x + to_whole(piece(0).way.place(piece(0).value) * static_cast<float>(in.w)), in.bottom() - to_whole(piece(1).way.place(piece(1).value) * static_cast<float>(in.h))};
}

std::optional<Component::PartMark> XyField::part_mark(const std::string &part) const
{
    const int index = named(part);
    return index < 0 || index > 1 ? std::nullopt : std::optional<PartMark>(line_mark(theme(), field(), puck().x, puck().y, index == 1));
}

void XyField::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = field(), in = inner();
    paint_title(p, label(), aside(), bounds().w, behind(), held());
    Look look = control_look(t, bit ? Variant::Outline : Variant::Soft, Tone::Neutral, static_cast<uint8_t>(state() & DISABLED), behind());
    look.deep = false;
    p.box(box, stop_radius(0), look);
    const uint32_t ground = look.filled ? look.fill : behind(), line = bit ? 0xFFFFFF : readable(colors.outline, ground, 1.5f), color = bit ? 0xFFFFFF : readable(tone_color(t, _options.tone), ground, 3);
    const int thick = LV_MAX(1, tiny ? 1 : t.px(2));
    const lv_point_t at = puck();
    // The marks of each: across the field, with their words at the edge
    for (const int part : {0, 1}) {
        const Mark *on = piece(part).way.mark_at(piece(part).value);
        for (const Mark &one : piece(part).way.marks()) {
            const float share = piece(part).way.place(*one.value);
            const int place = part ? in.bottom() - to_whole(share * static_cast<float>(in.h)) : in.x + to_whole(share * static_cast<float>(in.w));
            const uint32_t ink = bit ? 0xFFFFFF : &one == on ? color : mix(ground, line, 70);
            if (tiny) {
                part ? p.rect({box.x + 1, place, 2, 1}, 0, ink) : p.rect({place, box.bottom() - 3, 1, 2}, 0, ink);
                continue;
            }
            part ? p.rect({in.x, place, in.w, 1}, 0, ink) : p.rect({place, in.y, 1, in.h}, 0, ink);
            const int wide = LV_MIN(text_width(t.fonts.small, one.word) + 1, in.w / 2);
            const Box words = part ? Box{in.right() - wide, place - t.fonts.small.cap - t.px(5), wide, t.fonts.small.cap} : Box{LV_CLAMP(box.x + t.px(4), place + t.px(5), in.right() - wide), in.y, wide, t.fonts.small.cap};
            if (!one.word.empty() && words.y > box.y) {
                p.text(t.fonts.small, one.word, words, Align::Left, readable(colors.muted, ground));
            }
        }
    }
    const int part = in_hand();
    const uint32_t now = bit ? 0xFFFFFF : colors.focus;
    // Along what the dial moves. The way that nothing can go now is dim: x goes along the line that lies, and y along the one that stands
    if (part != 1) {
        const Box way = {box.x + thick, at.y - thick / 2, box.w - 2 * thick, part == 0 ? 2 * thick : thick};
        paint_part(p, !piece(0).off, way, [&] { p.rect(way, 0, part == 0 ? now : line); });
    }
    if (part != 0) {
        const Box way = {at.x - thick / 2, box.y + thick, part == 1 ? 2 * thick : thick, box.h - 2 * thick};
        paint_part(p, !piece(1).off, way, [&] { p.rect(way, 0, part == 1 ? now : line); });
    }
    const int radius = tiny ? 3 : t.metrics.thumb / 2;
    p.disc(at.x, at.y, radius + (tiny ? 1 : t.px(3)), ground);
    paint_part(p, can_use(0), {at.x - radius, at.y - radius, 2 * radius + 1, 2 * radius + 1}, [&] { p.disc(at.x, at.y, radius, color); });
    if (_options.sprung) {                              // Where it goes back to
        const int x = in.x + to_whole(piece(0).way.place(rest(0)) * static_cast<float>(in.w)), y = in.bottom() - to_whole(piece(1).way.place(rest(1)) * static_cast<float>(in.h));
        if (x != at.x || y != at.y) {
            p.circle(x, y, radius, thick, line);
        }
    }
}

// Both values. Where only one has words for where it is, it says which one that is
std::string XyField::aside() const
{
    const std::string x = written(0), y = written(1);
    if (x.empty() == y.empty()) {
        return joined({x, y});
    }
    const XyTarget *one = find_target(axis(x.empty()));
    const std::string called = one ? written_name(one->id, name_of_target(*one)) : std::string();
    return called.empty() ? x + y : word("name_and_value", {{"name", called}, {"value", x + y}});
}

void XyField::go_to(int x, int y)
{
    const Box in = inner();
    const float right = share(static_cast<float>(x - in.x) / static_cast<float>(LV_MAX(1, in.w))), up = share(static_cast<float>(in.bottom() - y) / static_cast<float>(LV_MAX(1, in.h)));
    const Ref<XyField> self(this);
    if (usable(0)) {
        finger_has(0);
        land(0, piece(0).way.under(right));
    }
    if (self && has_dial() && usable(1)) {
        finger_has(1);
        land(1, piece(1).way.under(up));
    }
}

bool XyField::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag) {
        const bool was = std::exchange(_dragged, false);
        if (was && touch.phase != Touch::Down && _options.sprung && held()) {
            stage()->let_go();
        }
        return false;
    }
    if (!_dragged && !field().contains(touch.x - touch.dx, touch.y - touch.dy)) {
        return false;
    }
    if (take_dial(0, true)) {
        _dragged = true;
        go_to(touch.x, touch.y);
    }
    return true;
}

void XyField::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    if (!field().contains(x, y)) {
        stage()->tapped_beside();
    } else if (take_dial(0, true) && !_options.sprung) {        // A tap holds nothing for long enough to move a spring
        go_to(x, y);
    }
}

std::string XyField::reads() const
{
    std::vector<std::string> all;
    for (const bool second : {false, true}) {
        const XyTarget *one = find_target(axis(second));
        all.push_back(word("name_and_value", {{"name", one ? name_of_target(*one) : word(second ? "part_y" : "part_x")}, {"value", one ? heard(second) : word("not_set")}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "xy_field")}, {"value", joined(all)}});
}

Ref<XyField> xy_field(lv_obj_t *parent, XyFieldOptions options)
{
    return make_with<XyField>(parent, std::move(options));
}

// --- XyzSurface ---------------------------------------------------------------------------------------------------

// The notes are those of General MIDI's percussion on channel 10. Where they lie is the kit's own: what is played most is largest, and nearest to the player
Constants<DrumPlace> drum_pads()
{
    static constexpr DrumPlace all[] = {
        {"crash", 49, 0, 0, 0.25f, 0.3f},           {"tom_high", 50, 0.25f, 0, 0.25f, 0.3f},       {"tom_low", 45, 0.5f, 0, 0.25f, 0.3f},  {"ride", 51, 0.75f, 0, 0.25f, 0.3f},
        {"hat", 42, 0, 0.3f, 0.3f, 0.35f},          {"snare", 38, 0.3f, 0.3f, 0.4f, 0.35f},        {"hat_open", 46, 0.7f, 0.3f, 0.3f, 0.35f}, {"kick", 36, 0, 0.65f, 1, 0.35f},
    };
    return all;
}

static const char *const MODES[] = {"pads", "faders", "drums", "free"};

XyzSurface::XyzSurface(lv_obj_t *parent, XyzSurfaceOptions options) : Component(parent, id_or(options.id, options.label, "surface"), options.label), _options(std::move(options))
{
    _options.columns = LV_CLAMP(1, _options.columns, 16), _options.rows = LV_CLAMP(1, _options.rows, 16);
    _modes = _options.modes;
    offer_mode();
    if (_options.faders.empty()) {
        _options.faders.resize(4);
    }
    int count = 0;
    for (SurfaceFader &one : _options.faders) {
        count++;
        one.value = share(one.value);
        one.id = !one.id.empty() ? one.id : make_id(one.label).empty() ? "fader-" + std::to_string(count) : std::string();
    }
    give_ids(_options.faders);
    fill_in();
    for (const SurfaceFader &one : _options.faders) {
        _endings += " -" + one.id;
    }
    _endings = "-mode" + _endings;
    set_width(_options.width);
    set_touchable(true);
}

// The pads that there are in this mode
void XyzSurface::fill_in()
{
    _pads.clear();
    if (_options.mode == SurfaceMode::Drums) {
        for (const DrumPlace &one : drum_pads()) {
            SurfacePad pad;
            pad.id = one.id, pad.note = one.note;
            for (const SurfacePad &said : _options.pads) {
                if (said.id == one.id) {
                    pad = said;
                    pad.note = said.note < 0 ? one.note : said.note;
                    break;                              // Of two of the same the first counts
                }
            }
            pad.label = pad.label.empty() ? word("drum_" + std::string(one.id)) : pad.label;
            _pads.push_back(std::move(pad));
        }
    } else if (_options.mode == SurfaceMode::Pads) {
        const size_t count = static_cast<size_t>(_options.columns * _options.rows);
        _pads.assign(_options.pads.begin(), _options.pads.begin() + static_cast<std::ptrdiff_t>(LV_MIN(count, _options.pads.size())));
        _pads.resize(count);
        for (size_t i = 0; i < count; i++) {
            _pads[i].id = !_pads[i].id.empty() ? _pads[i].id : make_id(_pads[i].label).empty() ? "pad-" + std::to_string(i + 1) : std::string();
        }
        give_ids(_pads);
    }
}

std::string XyzSurface::name(int pad) const
{
    const SurfacePad &one = _pads[static_cast<size_t>(pad)];
    return !one.label.empty() ? one.label : one.note >= 0 && one.note < musical::NOTES ? note_text(one.note, _options.middle_c, _options.flats) : word("pad_n", {{"n", std::to_string(pad + 1)}});
}

int XyzSurface::at(int finger) const
{
    for (size_t i = 0; i < _down.size(); i++) {
        if (_down[i].is.finger == finger) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<SurfaceTouch> XyzSurface::touches() const
{
    std::vector<SurfaceTouch> all;
    for (const Down &one : _down) {
        all.push_back(one.is);
    }
    return all;
}

Box XyzSurface::surface() const
{
    const int top = title_height(theme(), !label().empty());
    return {0, top, bounds().w, bounds().h - top};
}

int XyzSurface::stops() const
{
    return has_pads() ? static_cast<int>(_pads.size()) : _options.mode == SurfaceMode::Faders ? static_cast<int>(_options.faders.size()) : 0;
}

Box XyzSurface::stop_box(int stop) const
{
    const Theme &t = theme();
    const Box all = surface();
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const int gap = t.metrics.tiny ? 1 : t.px(6);
    const auto part = [&](float x, float y, float w, float h) {         // Edges first, so that no gap is wider than another
        const int left = to_whole(x * static_cast<float>(all.w + gap)), right = to_whole((x + w) * static_cast<float>(all.w + gap)), top = to_whole(y * static_cast<float>(all.h + gap)), low = to_whole((y + h) * static_cast<float>(all.h + gap));
        return Box{all.x + left, all.y + top, right - left - gap, low - top - gap};
    };
    if (_options.mode == SurfaceMode::Drums) {
        const DrumPlace &one = drum_pads()[static_cast<size_t>(stop)];
        return part(one.x, one.y, one.w, one.h);
    }
    const int columns = _options.mode == SurfaceMode::Faders ? stops() : _options.columns, rows = _options.mode == SurfaceMode::Faders ? 1 : _options.rows;
    return part(static_cast<float>(stop % columns) / static_cast<float>(columns), static_cast<float>(stop / columns) / static_cast<float>(rows), 1 / static_cast<float>(columns), 1 / static_cast<float>(rows));
}

int XyzSurface::place_under(float x, float y) const
{
    const Box all = surface();
    const int px = all.x + static_cast<int>(x * static_cast<float>(all.w)), py = all.bottom() - 1 - static_cast<int>(y * static_cast<float>(all.h));
    for (int i = 0; i < stops(); i++) {
        if (stop_box(i).contains(px, py)) {
            return i;
        }
    }
    return -1;
}

void XyzSurface::say_place(Down &one) const
{
    const Box all = surface(), box = has_pads() && one.place >= 0 ? stop_box(one.place) : all;
    const float x = static_cast<float>(all.x) + one.x * static_cast<float>(all.w), y = static_cast<float>(all.bottom()) - one.y * static_cast<float>(all.h);
    one.is.x = share((x - static_cast<float>(box.x)) / static_cast<float>(LV_MAX(1, box.w))), one.is.y = share((static_cast<float>(box.bottom()) - y) / static_cast<float>(LV_MAX(1, box.h)));
}

void XyzSurface::finger_down(const Finger &finger)
{
    const Ref<XyzSurface> self(this);
    if (const int before = at(finger.id); before >= 0) {
        end(before, {});
    }
    if (!self || !stage()->usable(*this) || at(finger.id) >= 0 || !(finger.x >= 0 && finger.x <= 1 && finger.y >= 0 && finger.y <= 1)) {
        return;
    }
    Down one;
    one.x = finger.x, one.y = finger.y;
    one.place = place_under(finger.x, finger.y);
    if (_options.mode != SurfaceMode::Free && one.place < 0) {
        return;                                         // Between two pads
    }
    one.is.finger = finger.id;
    if (one.place >= 0) {
        one.is.on = has_pads() ? _pads[static_cast<size_t>(one.place)].id : _options.faders[static_cast<size_t>(one.place)].id;
        one.is.note = has_pads() ? _pads[static_cast<size_t>(one.place)].note : -1;
    }
    one.is.pressure = share(finger.pressure), one.is.speed = share(finger.speed);
    say_place(one);
    _down.push_back(one);
    invalidate();
    const SurfaceTouch is = one.is;
    call(_options.on_start, is);
    if (self && at(finger.id) >= 0) {
        follow(one);
    }
}

void XyzSurface::follow(const Down &one)
{
    if (_options.mode == SurfaceMode::Faders && one.place >= 0 && one.place < stops()) {
        hand_has(one.place);
        put(one.place, units::rounded(LV_CLAMP(0.0f, one.y, 1.0f), 0.01f));
    }
}

void XyzSurface::finger_move(const Finger &finger)
{
    const int index = at(finger.id);
    if (index < 0 || !std::isfinite(finger.x) || !std::isfinite(finger.y)) {
        return;
    }
    if (!stage()->usable(*this)) {
        end_all();
        return;
    }
    Down &one = _down[static_cast<size_t>(index)];
    const SurfaceTouch before = one.is;
    one.x = LV_CLAMP(0.0f, finger.x, 1.0f), one.y = LV_CLAMP(0.0f, finger.y, 1.0f);
    one.is.pressure = share(finger.pressure);
    say_place(one);
    if (one.is.x != before.x || one.is.y != before.y || !same(one.is.pressure, before.pressure)) {
        invalidate();
        const Down now = one;
        const Ref<XyzSurface> self(this);
        call(_options.on_move, now.is);
        if (self && at(finger.id) >= 0) {
            follow(now);
        }
    }
}

void XyzSurface::finger_up(int finger, Maybe speed)
{
    if (const int index = at(finger); index >= 0) {
        end(index, speed);
    }
}

void XyzSurface::end(int index, Maybe speed)
{
    SurfaceTouch is = _down[static_cast<size_t>(index)].is;
    const int place = _down[static_cast<size_t>(index)].place;
    is.speed = share(speed);
    _down.erase(_down.begin() + index);
    if (std::none_of(_down.begin(), _down.end(), [&](const Down &one) { return one.place == place; })) {
        hand_gone(place);
    }
    invalidate();
    call(_options.on_end, is);
}

void XyzSurface::end_all()
{
    const Ref<XyzSurface> self(this);
    for (size_t left = _down.size(); self && left > 0 && !_down.empty(); left--) {
        end(0, {});
    }
}

std::function<void()> XyzSurface::owes()
{
    if (_down.empty() || !_options.on_end) {
        return {};
    }
    return [told = _options.on_end, all = touches()] {
        for (SurfaceTouch one : all) {
            one.speed = {};
            told(one);
        }
    };
}

// The one that it is in is there to choose from as well, as long as it is in that
void XyzSurface::offer_mode()
{
    _options.modes = _modes;
    if (std::find(_modes.begin(), _modes.end(), _options.mode) == _modes.end()) {
        _options.modes.insert(_options.modes.begin(), _options.mode);
    }
}

void XyzSurface::set_mode(SurfaceMode mode)
{
    if (mode == _options.mode) {
        return;
    }
    const Ref<XyzSurface> self(this);
    end_all();
    if (!self) {
        return;
    }
    if (held()) {
        stage()->let_go();
        if (!self) {
            return;
        }
    }
    _options.mode = mode;
    offer_mode();
    fill_in();
    invalidate();
    changed();
    stage()->rearranged(*this, [](int) { return -1; });
}

void XyzSurface::set_pads(std::vector<SurfacePad> pads)
{
    const std::vector<SurfacePad> before = _pads;
    _options.pads = std::move(pads);
    fill_in();
    for (Down &one : _down) {                           // Each touch stays that of its pad, wherever that is by now
        one.place = has_pads() ? same_in(_pads, before, one.place) : one.place;
    }
    invalidate();
    changed();
    if (has_pads()) {
        stage()->rearranged(*this, [&](int stop) { return same_in(_pads, before, stop); });
    }
}

bool XyzSurface::light(const std::string &pad, bool lit)
{
    bool found = false;
    for (std::vector<SurfacePad> *all : {&_pads, &_options.pads}) {
        for (SurfacePad &one : *all) {
            if (one.id == pad) {
                one.lit = lit;
                found = true;
            }
        }
    }
    if (found) {
        invalidate();
        changed();
    }
    return found;
}

bool XyzSurface::put(int fader, float value)
{
    SurfaceFader &one = _options.faders[static_cast<size_t>(fader)];
    value = share(value);
    if (value == one.value) {
        return false;
    }
    one.value = value;
    invalidate();
    changed();
    outdated(fader);
    const std::string id = one.id;
    call(_options.on_fader, id, value);
    return true;
}

bool XyzSurface::set_fader(const std::string &fader, float value)
{
    int at = 0;
    for (SurfaceFader &one : _options.faders) {
        if (one.id == fader && waits(at, [this, fader, value] { set_fader(fader, value); })) {
            return true;
        }
        at++;
        if (one.id == fader) {
            one.value = within(0, value, 1, one.value);
            invalidate();
            changed();
            return true;
        }
    }
    return false;
}

Maybe XyzSurface::fader(const std::string &fader) const
{
    for (const SurfaceFader &one : _options.faders) {
        if (one.id == fader) {
            return one.value;
        }
    }
    return {};
}

void XyzSurface::pushed(bool down)
{
    const Ref<XyzSurface> self(this);
    finger_up(DIAL_FINGER);
    const int stop = stage()->focused_stop();
    if (self && down && has_pads() && stop >= 0 && stop < stops()) {
        const Box all = surface(), box = stop_box(stop);
        Finger one;
        one.id = DIAL_FINGER;
        one.x = (static_cast<float>(box.cx() - all.x) + 0.5f) / static_cast<float>(LV_MAX(1, all.w)), one.y = (static_cast<float>(all.bottom() - 1 - box.cy()) + 0.5f) / static_cast<float>(LV_MAX(1, all.h));
        finger_down(one);
    }
}

void XyzSurface::activate(int)
{
    if (has_pads()) {
        const Ref<XyzSurface> self(this);
        pushed(true);
        if (self) {
            finger_up(DIAL_FINGER);
        }
    }
}

void XyzSurface::turned(int steps)
{
    const int stop = stage()->focused_stop();
    if (_options.mode == SurfaceMode::Faders && stop >= 0 && stop < stops()) {
        put(stop, units::stepped(_options.faders[static_cast<size_t>(stop)].value, 0.01f, LV_CLAMP(-1000, steps, 1000)));
    }
}

bool XyzSurface::touch(const Touch &touch)
{
    if (touch.phase == Touch::Up || touch.phase == Touch::Cancel) {
        if (at(ONLY_FINGER) >= 0) {
            stage()->keep_down(*this, false);
            finger_up(ONLY_FINGER);
        }
        return false;
    }
    const Box all = surface();
    const Finger one = finger_at(touch.x, touch.y, all);
    if (touch.phase == Touch::Down) {
        if (!all.contains(touch.x, touch.y) || !stage()->keep_down(*this, true)) {
            return false;
        }
        const Ref<XyzSurface> self(this);
        finger_down(one);
        return self && at(ONLY_FINGER) >= 0;
    }
    if (at(ONLY_FINGER) < 0) {
        return false;
    }
    finger_move(one);
    return true;
}

void XyzSurface::tapped(int x, int y)
{
    for (int i = 0; i < stops() && enabled(); i++) {
        if (stop_box(i).contains(x, y)) {
            take_dial(i, holds());                      // The touch has said all else
            return;
        }
    }
    if (!surface().contains(x, y)) {
        stage()->tapped_beside();
    }
}

void XyzSurface::describe(std::vector<Affordance> &to) const
{
    const std::string name = name_or(label(), "surface");
    Affordance one = about(Kind::List);
    if (has_pads()) {
        one.label = name;
        for (int i = 0; i < stops(); i++) {
            one.items.push_back({_pads[static_cast<size_t>(i)].id, this->name(i), _pads[static_cast<size_t>(i)].lit});
        }
        one.total = stops();
        one.focused = stage()->focused() == this ? stage()->focused_stop() : -1;
        to.push_back(one);
    }
    for (int i = 0; _options.mode == SurfaceMode::Faders && i < stops(); i++) {
        const SurfaceFader &is = _options.faders[static_cast<size_t>(i)];
        Affordance range = about(Kind::Range);
        range.id += "-" + is.id;
        range.label = word("label_and_part", {{"label", name}, {"part", is.label.empty() ? word("fader_n", {{"n", std::to_string(i + 1)}}) : is.label}});
        range.value = is.value, range.min = 0, range.max = 1, range.step = 0.01f;
        to.push_back(std::move(range));
    }
    one = about(Kind::List);
    one.id += "-mode";
    one.label = word("label_and_part", {{"label", name}, {"part", word("part_mode")}});
    for (const SurfaceMode mode : _options.modes) {
        const char *id = MODES[static_cast<int>(mode)];
        one.items.push_back({id, word("surface_" + std::string(id)), mode == _options.mode});
        one.focused = mode == _options.mode ? static_cast<int>(one.items.size()) - 1 : one.focused;
    }
    one.total = static_cast<int>(one.items.size());
    one.sets = true;
    to.push_back(std::move(one));
}

Result XyzSurface::perform(const std::string &which, const Operation &operation)
{
    if (which == id()) {                                // Going to a pad is all that others can do: pressing one is an event, and they would be late
        if (operation.op != Op::Move && operation.op != Op::Focus) {
            return Result::Unsupported;
        }
        const int now = stage()->focused() == this ? stage()->focused_stop() : -1, to = moved_by(now, operation, stops());
        if (to < 0) {
            return Result::BadArguments;
        }
        if (operation.op == Op::Move && to == now) {
            return Result::NoEffect;
        }
        stage()->turn_to(this, to);
        return Result::Done;
    }
    if (which == id() + "-mode") {
        if (operation.op != Op::Select) {
            return operation.op == Op::Move || operation.op == Op::Focus ? Result::NoEffect : Result::Unsupported;
        }
        for (const SurfaceMode mode : _options.modes) {
            if (operation.option == MODES[static_cast<int>(mode)] || (operation.option.empty() && mode == _options.mode)) {
                if (mode != _options.mode) {
                    const Ref<XyzSurface> self(this);
                    set_mode(mode);
                    if (self) {
                        call(_options.on_mode, mode);
                    }
                }
                return Result::Done;
            }
        }
        return Result::UnknownOption;
    }
    for (int i = 0; _options.mode == SurfaceMode::Faders && i < stops(); i++) {
        if (which != id() + "-" + _options.faders[static_cast<size_t>(i)].id) {
            continue;
        }
        if (operation.op == Op::Nudge) {
            return put(i, units::stepped(_options.faders[static_cast<size_t>(i)].value, 0.01f, operation.delta)) ? Result::Done : Result::NoEffect;
        }
        if (operation.op != Op::Set) {
            return Result::Unsupported;
        }
        if (!operation.option.empty()) {
            return Result::BadArguments;
        }
        put(i, units::rounded(operation.value, 0.01f));
        return Result::Done;
    }
    return Result::Unknown;
}

std::string XyzSurface::reads() const
{
    std::vector<std::string> all = {word("surface_" + std::string(MODES[static_cast<int>(_options.mode)]))}, some;
    if (has_pads()) {
        if (_options.mode == SurfaceMode::Pads) {
            all.push_back(word("columns_and_rows", {{"columns", std::to_string(_options.columns)}, {"rows", std::to_string(_options.rows)}}));
        }
        for (int i = 0; i < stops(); i++) {
            if (_pads[static_cast<size_t>(i)].lit) {
                some.push_back(name(i));
            }
        }
        if (!some.empty()) {
            all.push_back(word("name_and_value", {{"name", word("lit")}, {"value", joined(some)}}));
        }
    }
    for (int i = 0; _options.mode == SurfaceMode::Faders && i < stops(); i++) {
        const SurfaceFader &one = _options.faders[static_cast<size_t>(i)];
        all.push_back(word("name_and_value", {{"name", one.label.empty() ? word("fader_n", {{"n", std::to_string(i + 1)}}) : one.label}, {"value", number_text(one.value * 100, 1, "%")}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "surface")}, {"value", joined(all)}});
}

Extent XyzSurface::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty()) + (_options.height > 0 ? _options.height : sizes::SURFACE.of(t))};
}

void XyzSurface::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box all = surface();
    if (all.y) {
        const int at = focused_stop();
        paint_title(p, label(), at < 0 || at >= stops() ? std::string() : has_pads() ? name(at) : number_text(_options.faders[static_cast<size_t>(at)].value * 100, 1, "%"), bounds().w, behind(), held());
    }
    const uint32_t empty = cell_colors(t, tone_color(t, _options.tone), false, 0, behind()).fill, edge = cell_colors(t, tone_color(t, _options.tone), false, 0, behind()).line;
    const int line = tiny ? 1 : LV_MAX(1, t.px(2));
    if (!stops()) {
        const int radius = tiny ? 0 : t.px(16);
        p.rect(all, radius, edge), p.rect(all.inset(line), LV_MAX(0, radius - line), empty);
    }
    for (int i = 0; i < stops(); i++) {
        const Box box = stop_box(i);
        const int radius = stop_radius(i);
        const bool pads = has_pads();
        const std::optional<uint32_t> &own = pads ? _pads[static_cast<size_t>(i)].color : _options.faders[static_cast<size_t>(i)].color;
        const uint32_t color = own ? *own : tone_color(t, _options.tone);
        const bool lit = pads && _pads[static_cast<size_t>(i)].lit;
        const CellColors look = cell_colors(t, color, lit, 1, behind());
        const Box in = box.inset(line);
        p.rect(box, radius, look.line);
        p.rect(in, LV_MAX(0, radius - line), look.fill);
        uint32_t ink = look.ink;
        std::string words = pads ? _pads[static_cast<size_t>(i)].label.empty() && _pads[static_cast<size_t>(i)].note < 0 ? std::string() : name(i) : _options.faders[static_cast<size_t>(i)].label;
        if (!pads) {
            const float value = _options.faders[static_cast<size_t>(i)].value;
            const int high = to_whole(value * static_cast<float>(in.h)), fill_radius = LV_MIN(LV_MAX(0, radius - line), high / 2);
            const uint32_t light = bit ? 0xFFFFFF : mix(look.fill, color, 70);
            p.rect({in.x, in.bottom() - high, in.w, high}, fill_radius, light);
            p.rect({in.x, in.bottom() - LV_MAX(high, line), in.w, LV_MAX(tiny ? 1 : t.px(4), line)}, 0, bit ? 0xFFFFFF : readable(color, look.fill, 3));        // Its end is what counts
            const bool under = high > (tiny ? 9 : t.fonts.small.cap + t.px(12));
            ink = bit ? (under ? 0 : 0xFFFFFF) : readable(colors.background.on, under ? light : look.fill);
        }
        if (!words.empty() && !tiny) {
            const Face &face = pads && text_width(t.fonts.text, words) + t.px(12) <= in.w ? t.fonts.text : t.fonts.small;
            if (!pads) {
                p.text(face, words, {in.x + t.px(2), in.bottom() - face.cap - t.px(10), in.w - t.px(4), face.cap}, Align::Center, ink);
                continue;
            }
            const std::vector<std::string> lines = wrap_text(face, words, in.w - t.px(8), LV_CLAMP(1, in.h / LV_MAX(1, static_cast<int>(face.line)), 2));
            const int high = face.cap + (static_cast<int>(lines.size()) - 1) * face.line;
            p.lines(face, lines, {in.x + t.px(4), in.cy() - high / 2, in.w - t.px(8), high}, Align::Center, ink);
        }
    }
    for (const Down &one : _down) {
        const int x = all.x + to_whole(one.x * static_cast<float>(all.w)), y = all.bottom() - to_whole(one.y * static_cast<float>(all.h));
        const bool lit = has_pads() && one.place >= 0 && _pads[static_cast<size_t>(one.place)].lit;
        const uint32_t ground = lit ? cell_colors(t, _pads[static_cast<size_t>(one.place)].color.value_or(tone_color(t, _options.tone)), true, 1, behind()).fill : empty;
        paint_press(p, x, y, one.is.pressure, bit ? (lit ? 0 : 0xFFFFFF) : readable(colors.focus, ground, 3), ground);
    }
}

Ref<XyzSurface> xyz_surface(lv_obj_t *parent, XyzSurfaceOptions options)
{
    return make_with<XyzSurface>(parent, std::move(options));
}

} // namespace arx
