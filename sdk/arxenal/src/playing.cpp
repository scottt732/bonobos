#include "../playing.hpp"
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

static const char *const SHARPS[] = {"note_c", "note_c_sharp", "note_d", "note_d_sharp", "note_e", "note_f", "note_f_sharp", "note_g", "note_g_sharp", "note_a", "note_a_sharp", "note_b"};
static const char *const FLATS[] = {"note_c", "note_d_flat", "note_d", "note_e_flat", "note_e", "note_f", "note_g_flat", "note_g", "note_a_flat", "note_a", "note_b_flat", "note_b"};

static int in_octave(int note)
{
    return ((note % 12) + 12) % 12;
}

static std::string pitch_word(int note, bool flats)
{
    return word((flats ? FLATS : SHARPS)[in_octave(note)]);
}

std::string note_text(int note, MiddleC middle, bool flats)
{
    return word("note_name", {{"note", pitch_word(note, flats)}, {"octave", std::to_string(musical::octave_of(note, middle))}});
}

static bool among(const std::vector<int> &notes, int note)
{
    return std::any_of(notes.begin(), notes.end(), [&](int one) { return in_octave(one) == in_octave(note); });
}

// --- Keys ---------------------------------------------------------------------------------------------------------

Keys::Keys(lv_obj_t *parent, KeysOptions options) : Parted(parent, id_or(options.id, options.label, "keys"), options.label), _options(std::move(options))
{
    _options.from = LV_CLAMP(0, _options.from, musical::NOTES - 1);
    _options.to = LV_CLAMP(_options.from, _options.to, musical::NOTES - 1);
    _board = musical::Board(_options.from, _options.to);
    _options.from = _board.from(), _options.to = _board.to();
    _options.velocity = LV_CLAMP(1, _options.velocity, 127);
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

void Keys::set_held(std::vector<int> notes)
{
    _options.held = std::move(notes);
    invalidate();
}

void Keys::set_highlight(std::vector<int> notes)
{
    _options.highlight = std::move(notes);
    invalidate();
}

void Keys::set_octave(int octave)
{
    if (places()) {
        set_part(0, static_cast<float>(octave));
        _options.octave = static_cast<int>(piece(0).value);
        invalidate();
    }
}

void Keys::part_changed(int)
{
    _options.octave = static_cast<int>(piece(0).value);
    call(_options.on_octave, _options.octave);
}

std::string Keys::part_says(int, float value) const
{
    const int by = 12 * static_cast<int>(value);
    const auto end = [&](int note) { return note_text(LV_CLAMP(0, note + by, musical::NOTES - 1), _options.middle_c, _options.flats); };
    return word("low_to_high", {{"low", end(_options.from)}, {"high", end(_options.to)}});
}

std::string Keys::reads() const
{
    std::vector<std::string> all = {part_says(0, static_cast<float>(_options.octave))};
    std::vector<std::string> notes;
    for (int note = 0; note < musical::NOTES; note++) {
        if (note == _note || std::find(_options.held.begin(), _options.held.end(), note) != _options.held.end()) {
            notes.push_back(note_text(note, _options.middle_c, _options.flats));
        }
    }
    if (!notes.empty()) {
        all.push_back(word("name_and_value", {{"name", word("held")}, {"value", joined(notes)}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "keys")}, {"value", joined(all)}});
}

Extent Keys::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, title_height(t, !label().empty() || places()) + (_options.height > 0 ? _options.height : sizes::KEYS_HEIGHT.of(t))};
}

Box Keys::board() const
{
    const int top = title_height(theme(), !label().empty() || places());
    return {0, top, bounds().w, bounds().h - top};
}

Box key_box(const Theme &theme, const musical::Board &board, const Box &around, int note)
{
    const int all = LV_MAX(1, board.whites()), before = board.before(note);
    const auto edge = [&](int white) { return around.x + around.w * white / all; };
    if (!musical::is_black(note)) {
        return {edge(before), around.y, edge(before + 1) - edge(before), around.h};
    }
    const int wide = LV_MAX(theme.metrics.tiny ? 3 : 2, around.w / all * 6 / 10) | 1;        // Over the edge between two white ones
    return {edge(before) - wide / 2, around.y, wide, around.h * 6 / 10};
}

ControlPart octave_part(const std::string &label, int octave, int least, int most)
{
    ControlPart one;
    one.ending = "-octave";
    one.label = word("label_and_part", {{"label", label}, {"part", word("part_octave")}});
    one.way = Travel(static_cast<float>(least), static_cast<float>(most), 1);
    one.value = static_cast<float>(octave);
    one.standard = least <= 0 && most >= 0 ? Maybe(0) : Maybe();
    return one;
}

Box octave_box(const Theme &t, const std::string &words, int width)
{
    const int wide = LV_MIN(width, (t.metrics.tiny ? 18 : t.px(76)) + text_width(t.body(), words)), high = title_height(t, true);
    return {width - wide, 0, wide, high - (t.metrics.tiny ? 1 : t.px(4))};
}

void paint_octave(Painter &p, const Box &box, const std::string &words, bool can_less, bool can_more, bool held, uint32_t behind)
{
    const Theme &t = p.theme;
    const bool tiny = t.metrics.tiny;
    const uint32_t ink = readable(t.colors().background.on, behind), arrow = t.skin.one_bit() ? 0xFFFFFF : readable(t.colors().primary.color, behind, 3);
    const int size = tiny ? 7 : t.icon(Size::Small) * 8 / 10, side = tiny ? 4 : t.px(18);
    p.icon(icons::chevron_left, box.x + side, box.cy(), size, can_less ? arrow : no_further(ink, t, behind));
    p.icon(icons::chevron_right, box.right() - side, box.cy(), size, can_more ? arrow : no_further(ink, t, behind));
    p.text(t.body(), words, {box.x + 2 * side, box.y, box.w - 4 * side, box.h}, Align::Center, held ? readable(t.colors().primary.color, behind) : ink);
}

Box Keys::key_box(int key) const
{
    return arx::key_box(theme(), _board, board(), _options.from + key);
}

int Keys::key_under(int x, int y) const
{
    int found = -1;
    for (int i = 0; i < keys(); i++) {                  // The black ones are over the others
        if (key_box(i).contains(x, y) && (found < 0 || musical::is_black(_options.from + i))) {
            found = i;
        }
    }
    return found;
}

Box Keys::stop_box(int stop) const
{
    if (stop < places()) {
        return octave_box(theme(), part_says(0, static_cast<float>(_options.octave)), bounds().w);
    }
    return stop < stops() ? key_box(stop - places()) : Box{0, 0, 1, 1};
}

void Keys::strike(int key, int velocity)
{
    if (_note >= 0) {                                   // Begun by what a callback did in between. It ends first
        const Ref<Keys> self(this);
        lift();
        if (!self || _note >= 0) {
            return;
        }
    }
    if (key < 0 || !there_is(key)) {
        return;
    }
    _key = key, _note = note_at(key);
    invalidate();
    call(_options.on_note, _note, velocity, true);
}

void Keys::lift()
{
    const int note = std::exchange(_note, -1);
    _key = -1;
    if (note >= 0) {
        invalidate();
        call(_options.on_note, note, 0, false);         // The one that began, whatever the octave is by now
    }
}

std::function<void()> Keys::owes()
{
    return _note < 0 || !_options.on_note ? std::function<void()>() : [told = _options.on_note, note = _note] { told(note, 0, false); };
}

void Keys::pushed(bool down)
{
    const Ref<Keys> self(this);
    lift();
    if (self && down) {
        strike(stage()->focused_stop() - places(), _options.velocity);
    }
}

void Keys::activate(int stop)
{
    if (stop < places()) {
        Parted::activate(stop);
        return;
    }
    const Ref<Keys> self(this);
    strike(stop - places(), _options.velocity);
    if (self) {
        lift();
    }
}

bool Keys::touch(const Touch &touch)
{
    const Ref<Keys> self(this);
    if (touch.phase == Touch::Up || touch.phase == Touch::Cancel) {
        if (_note >= 0) {
            stage()->keep_down(*this, false);
            lift();
        }
        return false;
    }
    const bool playing = _note >= 0;
    const int key = key_under(touch.x, touch.y);
    if ((touch.phase == Touch::Drag && !playing) || key == _key || (playing && key < 0)) {
        return playing;                                 // Beside the keys the last one goes on
    }
    const Box box = key < 0 ? Box{} : key_box(key);
    const int velocity = !_options.by_place ? _options.velocity : LV_CLAMP(1, 1 + (touch.y - box.y) * 126 / LV_MAX(1, box.h - 1), 127);
    if (playing) {
        lift();
    } else if (key >= 0 && !stage()->keep_down(*this, true)) {
        return true;
    }
    if (self && stage()->usable(*this)) {
        strike(key, velocity);
    }
    return true;
}

void Keys::tapped(int x, int y)
{
    const int key = key_under(x, y);
    if (!enabled()) {
        return;
    }
    if (key >= 0) {
        take_dial(places() + key);                           // It has sounded already
    } else if (places() && stop_box(0).contains(x, y)) {
        if (hold_part(0)) {
            put(0, piece(0).value + (x < stop_box(0).cx() ? -1.0f : 1.0f));
        }
    } else {
        stage()->tapped_beside();
    }
}

void Keys::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const KeyColors look = key_colors(t, behind());
    if (board().y) {
        paint_title(p, label(), {}, bounds().w - (places() ? stop_box(0).w : 0), behind());
    }
    if (places()) {
        paint_octave(p, stop_box(0), part_says(0, static_cast<float>(_options.octave)), piece(0).value > piece(0).way.min(), piece(0).value < piece(0).way.max(), in_hand() == 0, behind());
    }
    const auto down = [&](int key) { return _key == key || std::find(_options.held.begin(), _options.held.end(), note_at(key)) != _options.held.end(); };
    for (const bool black : {false, true}) {
        for (int i = 0; i < keys(); i++) {
            if (musical::is_black(_options.from + i) != black) {
                continue;
            }
            const Box box = key_box(i);
            const bool is_down = down(i), there = there_is(i);
            const int gap = tiny ? 1 : LV_MAX(1, t.px(2)), radius = tiny ? 0 : t.px(5);
            const uint32_t fill = !there ? (black ? look.gone_black : look.gone_white) : is_down && !bit ? look.down : black ? look.black : look.white;
            if (black) {
                p.rect(box, radius, bit ? 0xFFFFFF : look.line);
                p.rect(tiny ? box.inset(1, 0) : box.inset(gap, 0), LV_MAX(0, radius - gap), bit && is_down ? 0xFFFFFF : fill);
                p.rect({box.x, box.bottom() - gap, box.w, gap}, 0, bit ? 0 : look.line);
            } else {
                p.rect({box.x, box.y, box.w - gap, box.h}, radius, fill);
                if (bit && is_down) {                   // Its lower part is dark
                    p.rect(Box{box.x, box.y + box.h * 6 / 10, box.w - gap, box.h * 4 / 10}.inset(1), 0, 0);
                }
            }
            if (there && among(_options.highlight, note_at(i))) {
                const int dot = tiny ? 1 : LV_MIN(t.px(6), box.w / 3), y = box.bottom() - (black ? 3 : _options.names != KeyNames::None && !tiny ? 2 : 1) * dot - (black || tiny ? 2 : t.fonts.small.cap + t.px(4));
                p.disc(box.x + (box.w - (black ? 0 : gap)) / 2, y, dot, is_down ? (bit ? 0xFFFFFF : look.ink_down) : black ? (bit ? 0xFFFFFF : look.mark_black) : look.mark_white);
            }
            if (!tiny && !black && there && (_options.names == KeyNames::All || (_options.names == KeyNames::C && in_octave(note_at(i)) == 0))) {
                const std::string name = note_text(note_at(i), _options.middle_c, _options.flats);
                const Box low = {box.x, box.bottom() - t.fonts.small.cap - t.px(8), box.w - gap, t.fonts.small.cap};
                p.text(t.fonts.small, text_width(t.fonts.small, name) <= low.w ? name : pitch_word(note_at(i), _options.flats), low, Align::Center, is_down ? (bit ? 0xFFFFFF : look.ink_down) : look.ink_white);
            }
        }
    }
}

Ref<Keys> keys(lv_obj_t *parent, KeysOptions options)
{
    return make_with<Keys>(parent, std::move(options));
}

// --- StepSequencer ------------------------------------------------------------------------------------------------

StepSequencer::StepSequencer(lv_obj_t *parent, StepSequencerOptions options) : Celled(parent, id_or(options.id, options.label, "steps"), options.label, {}, options.tone), _options(std::move(options))
{
    if (_options.rows.empty()) {
        _options.rows.push_back({"row", ""});
    }
    give_ids(_options.rows);
    _options.steps = LV_CLAMP(1, _options.steps, 64);
    _options.group = LV_MAX(1, _options.group);
    _options.length = _options.length > 0 ? LV_MIN(_options.length, _options.steps) : _options.steps;
    _cells.resize(_options.rows.size() * static_cast<size_t>(_options.steps));
    for (const bool amount : {false, true}) {
        for (int i = 0; i < cells() && (!amount || _options.amounts); i++) {
            _endings += (_endings.empty() ? "" : " ") + ending(i) + (amount ? "-amount" : "");
        }
    }
    _endings += _options.on_length ? " -length" : "";
    set_on(std::vector<SequencerStep>(_options.on));
    set_width(_options.width);
}

std::string StepSequencer::ending(int index) const
{
    const std::string number = "-" + std::to_string(index % _options.steps + 1);
    return _options.rows.size() == 1 && row(index).label.empty() ? number : "-" + row(index).id + number;
}

std::string StepSequencer::name(int index) const
{
    const std::string &label = row(index).label, number = std::to_string(index % _options.steps + 1);
    return word("name_and_value", {{"name", label.empty() ? word("step") : label}, {"value", number}});
}

std::vector<SequencerStep> StepSequencer::on() const
{
    std::vector<SequencerStep> all;
    for (int i = 0; i < cells(); i++) {
        const State &one = _cells[static_cast<size_t>(i)];
        if (one.on || one.amount != 0) {
            all.push_back({row(i).id, i % _options.steps + 1, one.on, _options.amounts ? one.amount : 1});
        }
    }
    return all;
}

void StepSequencer::set_on(const std::vector<SequencerStep> &steps)
{
    const int down = held_by_hand();
    const float amount = down >= 0 ? _cells[static_cast<size_t>(down)].amount : 0;
    std::fill(_cells.begin(), _cells.end(), State());
    std::vector<bool> said(_cells.size());              // Of one that is named twice the first counts
    for (const SequencerStep &one : steps) {
        for (int i = 0; i < cells(); i++) {
            if (!said[static_cast<size_t>(i)] && i % _options.steps + 1 == one.step && (row(i).id == one.row || (one.row.empty() && _options.rows.size() == 1))) {
                said[static_cast<size_t>(i)] = true;
                _cells[static_cast<size_t>(i)] = {one.on, _options.amounts ? fit(one.amount) : 0.0f};
            }
        }
    }
    if (down >= 0 && has_finger(down)) {                // The one that a hand holds goes by the hand
        say_amount(down, std::exchange(_cells[static_cast<size_t>(down)].amount, amount));
    }
    invalidate();
    changed();
}

void StepSequencer::set_playhead(int step)
{
    if (step != _options.playhead) {
        _options.playhead = step;
        invalidate();
    }
}

void StepSequencer::set_length(int length)
{
    length = length > 0 ? LV_MIN(length, _options.steps) : _options.steps;       // 0 is all, as in the options
    if (length != _options.length) {
        _options.length = length;
        invalidate();
        changed();
    }
}

bool StepSequencer::put_length(int length)
{
    const int before = _options.length;
    set_length(LV_MAX(1, length));
    if (_options.length == before) {
        return false;
    }
    call(_options.on_length, _options.length);
    return true;
}

void StepSequencer::tell_on(int index)
{
    State &one = _cells[static_cast<size_t>(index)];
    if (_options.amounts && one.on && one.amount == 0) {
        one.amount = 1;                                 // A step without any would be on and not be heard
    }
    call(_options.on_change, row(index).id, index % _options.steps + 1, one.on);
}

void StepSequencer::tell_amount(int index)
{
    call(_options.on_amount, row(index).id, index % _options.steps + 1, _cells[static_cast<size_t>(index)].amount);
}

bool StepSequencer::holds() const
{
    return _options.on_length && (stage() && stage()->focused() == this ? stage()->focused_stop() == cells() : cells() == 0);
}

void StepSequencer::activate(int stop)
{
    if (stop < cells()) {
        Celled::activate(stop);
    }
}

void StepSequencer::turned(int steps)
{
    if (held()) {
        put_length(static_cast<int>(LV_CLAMP(static_cast<int64_t>(1), static_cast<int64_t>(_options.length) + steps, static_cast<int64_t>(_options.steps))));
    } else {
        Celled::turned(steps);
    }
}

bool StepSequencer::touch(const Touch &touch)
{
    return _options.amounts ? Celled::touch(touch) : false;
}

void StepSequencer::tapped(int x, int y)
{
    for (int i = 0; i < cells(); i++) {
        if (stop_box(i).contains(x, y)) {
            Celled::tapped(x, y);
            return;
        }
    }
    if (_options.on_length && stop_box(cells()).contains(x, y)) {
        Component::tapped(x, y);
    } else {
        stage()->tapped_beside();
    }
}

void StepSequencer::describe(std::vector<Affordance> &to) const
{
    std::vector<Affordance> amounts;
    for (int i = 0; i < cells(); i++) {
        std::vector<Affordance> both;
        describe_one(both, i, id() + ending(i), id() + ending(i) + "-amount", name(i));
        to.push_back(std::move(both[0]));
        if (_options.amounts) {
            to.push_back(std::move(both[1]));
        }
    }
    if (_options.on_length) {
        Affordance one = about(Kind::Range);
        one.id += "-length";
        one.label = word("label_and_part", {{"label", name_or(label(), "steps")}, {"part", word("part_length")}});
        one.value = static_cast<float>(_options.length), one.min = 1, one.max = static_cast<float>(_options.steps);
        to.push_back(std::move(one));
    }
}

Result StepSequencer::perform(const std::string &which, const Operation &operation)
{
    if (which == id() + "-length" && _options.on_length) {
        if (operation.op == Op::Nudge) {
            const int64_t to = LV_CLAMP(static_cast<int64_t>(1), static_cast<int64_t>(_options.length) + static_cast<int>(operation.delta), static_cast<int64_t>(_options.steps));
            return put_length(static_cast<int>(to)) ? Result::Done : Result::NoEffect;
        }
        if (operation.op != Op::Set) {
            return Result::Unsupported;
        }
        if (!operation.option.empty()) {
            return Result::BadArguments;
        }
        put_length(to_whole(LV_CLAMP(1.0f, static_cast<float>(operation.value), 64.0f)));
        return Result::Done;
    }
    for (int i = 0; i < cells(); i++) {
        if (which == id() + ending(i)) {
            return operate_on(i, operation);
        }
        if (_options.amounts && which == id() + ending(i) + "-amount") {
            return operate_amount(i, operation);
        }
    }
    return Result::Unknown;
}

std::string StepSequencer::reads() const
{
    std::vector<std::string> all;
    for (size_t r = 0; r < _options.rows.size(); r++) {
        std::string steps;
        for (int i = 0; i < _options.steps; i++) {
            if (_cells[r * static_cast<size_t>(_options.steps) + static_cast<size_t>(i)].on) {
                steps += (steps.empty() ? "" : " ") + std::to_string(i + 1);
            }
        }
        if (!steps.empty()) {
            all.push_back(_options.rows[r].label.empty() ? steps : word("name_and_value", {{"name", _options.rows[r].label}, {"value", steps}}));
        }
    }
    return word("label_and_value", {{"label", name_or(label(), "steps")}, {"value", all.empty() ? word("all_off") : joined(all)}});
}

StepSequencer::Way StepSequencer::way(int width) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    int side = 0;
    for (const Choice &one : _options.rows) {
        side = LV_MAX(side, tiny ? 0 : one.icon ? t.icon(Size::Small) : text_width(t.fonts.small, one.label));
    }
    side = side ? LV_MIN(side + 1, width * 3 / 10) + t.px(10) : 0;
    const int gap = this->gap(), apart = tiny ? 1 : t.px(8), least = tiny ? 5 : t.px(26);
    int line = _options.steps, wide = 0;
    for (;; line = (line + 1) / 2) {                    // Half as many beside each other, until each has room for a finger
        wide = (width - side - (line - 1) * gap - (line - 1) / _options.group * apart) / line;
        if (wide >= least || line <= LV_MAX(4, _options.group)) {
            break;
        }
    }
    const int most = sizes::GRID_CELL.of(t);
    wide = LV_CLAMP(2, wide, most);
    const int high = LV_CLAMP(sizes::STEP.of(t), wide, tiny ? 9 : t.px(44)) + row_gap();
    return {side, wide, high, line, static_cast<int>(_options.rows.size()) * high + (tiny ? 3 : t.px(14))};
}

Box StepSequencer::cell_box(int index, int width) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Way way = this->way(width);
    const int step = index % _options.steps, row = index / _options.steps, at = step % way.line, gap = this->gap(), apart = tiny ? 1 : t.px(8);
    const int all = way.side + way.line * way.wide + (way.line - 1) * gap + (way.line - 1) / _options.group * apart;
    return {LV_MAX(0, width - all) / 2 + way.side + at * (way.wide + gap) + at / _options.group * apart, title_height(t, !label().empty() || _options.on_length) + (tiny ? 2 : t.px(10)) + step / way.line * way.block + row * way.high, way.wide, way.high - row_gap()};
}

Extent StepSequencer::measure(int width)
{
    const Theme &t = theme();
    width = width == NATURAL ? t.metrics.column() : width;
    const Way way = this->way(width);
    return {width, title_height(t, !label().empty() || _options.on_length) + (t.metrics.tiny ? 2 : t.px(10)) + (_options.steps + way.line - 1) / way.line * way.block};
}

Box StepSequencer::stop_box(int stop) const
{
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    if (stop < cells()) {
        return cell_box(stop, bounds().w);
    }
    const Theme &t = theme();
    const int wide = text_width(t.body(), word("digits_of", {{"n", std::to_string(_options.steps)}, {"all", std::to_string(_options.steps)}})) + (t.metrics.tiny ? 4 : t.px(20));
    return {bounds().w - wide, 0, wide, title_height(t, true) - (t.metrics.tiny ? 1 : t.px(4))};
}

void StepSequencer::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int at = _down >= 0 ? _down : focused_stop();
    const std::string length = word("digits_of", {{"n", std::to_string(_options.length)}, {"all", std::to_string(_options.steps)}});
    if (title_height(t, !label().empty() || _options.on_length)) {
        const bool on_step = at >= 0 && at < cells();
        const std::string says = on_step ? (_options.amounts ? word("label_and_value", {{"label", name(at)}, {"value", _cells[static_cast<size_t>(at)].on || _cells[static_cast<size_t>(at)].amount != 0 ? percent(at) : word("cell_off")}}) : name(at)) : label();
        paint_title(p, says, _options.on_length ? length : std::string(), bounds().w, behind(), held());
    }
    const Way way = this->way(bounds().w);
    for (int i = 0; i < cells(); i += way.line) {       // The names, again in each block
        const int step = i % _options.steps;
        const Choice &one = row(i);
        const Box box = stop_box(i);
        if (!way.side || step % way.line) {
            continue;
        }
        const uint32_t ink = readable(at >= 0 && at < cells() && at / _options.steps == i / _options.steps ? t.colors().background.on : t.colors().muted, behind());
        if (one.icon) {
            p.icon(*one.icon, box.x - t.px(10) - t.icon(Size::Small) / 2, box.cy(), t.icon(Size::Small), ink);
        } else {
            p.text(t.fonts.small, one.label, {box.x - way.side, box.y, way.side - t.px(10), box.h}, Align::Right, ink);
        }
    }
    const int before = p.opa;
    for (int i = 0; i < cells(); i++) {
        const Box box = stop_box(i);
        if (i % _options.steps >= _options.length) {    // It isn't played
            if (bit) {
                p.rect({box.cx(), box.cy(), 1, 1}, 0, 0xFFFFFF);
                continue;
            }
            p.opa = before * 35 / 100;
        }
        if (_options.amounts) {
            paint_one(p, box, i, {});
        } else {                                        // Only on or off, so there is no bar
            const State &one = _cells[static_cast<size_t>(i)];
            const CellColors look = cell_colors(t, tone_color(t, _options.tone), one.on, 1, behind());
            const int radius = stop_radius(i), line = tiny ? 1 : LV_MAX(1, t.px(2));
            p.rect(box, radius, look.line);
            p.rect(box.inset(line), LV_MAX(0, radius - line), look.fill);
        }
        p.opa = before;
    }
    if (_options.playhead >= 1 && _options.playhead <= _options.steps) {        // A bar over and one below all rows
        const Box first = stop_box(_options.playhead - 1), last = stop_box(cells() - _options.steps + _options.playhead - 1);
        const int thick = tiny ? 1 : t.px(4), gap = tiny ? 1 : t.px(3);
        const uint32_t color = bit ? 0xFFFFFF : readable(t.colors().focus, behind(), 3);
        p.rect({first.x, first.y - gap - thick, first.w, thick}, 0, color);
        p.rect({last.x, last.bottom() + gap, last.w, thick}, 0, color);
    }
}

Ref<StepSequencer> step_sequencer(lv_obj_t *parent, StepSequencerOptions options)
{
    return make_with<StepSequencer>(parent, std::move(options));
}

// --- ClipGrid -----------------------------------------------------------------------------------------------------

ClipGrid::ClipGrid(lv_obj_t *parent, ClipGridOptions options) : Component(parent, id_or(options.id, options.label, "clips"), options.label), _options(std::move(options))
{
    place_them();
    set_width(_options.width);
    set_touchable(true);
}

void ClipGrid::place_them()
{
    give_ids(_options.tracks), give_ids(_options.scenes);
    _places.clear();
    std::vector<std::string> names;
    const int tracks = static_cast<int>(_options.tracks.size()), scenes = static_cast<int>(_options.scenes.size());
    for (int scene = 0; scene < scenes; scene++) {
        for (int track = 0; track < tracks; track++) {
            _places.push_back({track, scene, {}});
            names.push_back("-" + _options.tracks[static_cast<size_t>(track)].id + "-" + _options.scenes[static_cast<size_t>(scene)].id);
        }
        if (_options.on_scene) {
            _places.push_back({-1, scene, {}});
            names.push_back("-scene-" + _options.scenes[static_cast<size_t>(scene)].id);
        }
    }
    for (int track = 0; track < tracks && _options.on_stop; track++) {
        _places.push_back({track, -1, {}});
        names.push_back("-stop-" + _options.tracks[static_cast<size_t>(track)].id);
    }
    std::vector<std::string> ids = names;
    give_ids(ids, names);
    _endings.clear();
    for (size_t i = 0; i < ids.size(); i++) {
        _places[i].ending = ids[i];
        _endings += (i ? " " : "") + ids[i];
    }
}

void ClipGrid::set_names(std::vector<Choice> tracks, std::vector<Choice> scenes)
{
    const std::vector<Place> before = _places;
    _options.tracks = std::move(tracks), _options.scenes = std::move(scenes);
    place_them();
    resize();
    stage()->rearranged(*this, [&](int stop) {
        for (int i = 0; i < stops() && stop >= 0 && stop < static_cast<int>(before.size()); i++) {
            if (_places[static_cast<size_t>(i)].ending == before[static_cast<size_t>(stop)].ending) {
                return i;
            }
        }
        return -1;
    });
}

const Clip *ClipGrid::at(const Place &place) const
{
    for (const Clip &one : _options.clips) {
        if (place.track >= 0 && place.scene >= 0 && one.track == _options.tracks[static_cast<size_t>(place.track)].id && one.scene == _options.scenes[static_cast<size_t>(place.scene)].id) {
            return &one;
        }
    }
    return nullptr;
}

ClipState ClipGrid::state_at(const Place &place) const
{
    const Clip *one = at(place);
    return one ? one->state : ClipState::Empty;
}

void ClipGrid::set_clips(std::vector<Clip> clips)
{
    _options.clips = std::move(clips);
    invalidate();
    changed();
}

bool ClipGrid::set_state(const std::string &track, const std::string &scene, ClipState state)
{
    for (const Place &place : _places) {
        if (place.track < 0 || place.scene < 0 || _options.tracks[static_cast<size_t>(place.track)].id != track || _options.scenes[static_cast<size_t>(place.scene)].id != scene) {
            continue;
        }
        if (const Clip *one = at(place)) {
            const_cast<Clip *>(one)->state = state;
        } else {
            _options.clips.push_back({track, scene, {}, state, {}});
        }
        invalidate();
        changed();
        return true;
    }
    return false;
}

static bool runs(ClipState state)
{
    return state == ClipState::Playing || state == ClipState::Queued || state == ClipState::Recording;
}

void ClipGrid::activate(int stop)
{
    if (stop < 0 || stop >= stops()) {
        return;
    }
    const Place &place = _places[static_cast<size_t>(stop)];
    const std::string track = place.track < 0 ? "" : _options.tracks[static_cast<size_t>(place.track)].id, scene = place.scene < 0 ? "" : _options.scenes[static_cast<size_t>(place.scene)].id;
    if (place.track < 0) {
        call(_options.on_scene, scene);
    } else if (place.scene < 0) {
        call(_options.on_stop, track);
    } else if (usable(place)) {
        call(_options.on_clip, track, scene, !runs(state_at(place)));
    }
}

static std::string called(const Choice &one)
{
    return one.label.empty() ? one.id : one.label;
}

std::string ClipGrid::name(const Place &place) const
{
    if (place.track < 0) {
        return word("scene_named", {{"scene", called(_options.scenes[static_cast<size_t>(place.scene)])}});
    }
    const std::string track = called(_options.tracks[static_cast<size_t>(place.track)]);
    return place.scene < 0 ? word("stop_named", {{"track", track}}) : word("label_and_part", {{"label", track}, {"part", called(_options.scenes[static_cast<size_t>(place.scene)])}});
}

static std::string state_word(ClipState state)
{
    static const char *const words[] = {"clip_empty", "clip_stopped", "clip_queued", "clip_playing", "clip_recording"};
    return word(words[static_cast<int>(state)]);
}

void ClipGrid::describe(std::vector<Affordance> &to) const
{
    for (const Place &place : _places) {
        if (!usable(place)) {
            continue;                                   // There is nothing to play or to stop
        }
        const bool all = place.track < 0 || place.scene < 0;
        Affordance one = about(all ? Kind::Action : Kind::Toggle);
        one.id += place.ending;
        one.label = name(place);
        if (!all) {
            const Clip *clip = at(place);
            one.label = word("label_and_value", {{"label", one.label}, {"value", joined({clip ? clip->name : std::string(), state_word(state_at(place))})}});
            one.on = runs(state_at(place));
        }
        to.push_back(std::move(one));
    }
}

Result ClipGrid::perform(const std::string &which, const Operation &operation)
{
    for (int i = 0; i < stops(); i++) {
        const Place &place = _places[static_cast<size_t>(i)];
        if (which != id() + place.ending) {
            continue;
        }
        bool on = false;
        const bool all = place.track < 0 || place.scene < 0;
        const Result can = all ? press_only(operation) : switch_only(operation, on);
        if (can == Result::Done && (all || on != runs(state_at(place)))) {
            activate(i);
        }
        return can;
    }
    return Result::Unknown;
}

std::string ClipGrid::reads() const
{
    std::vector<std::string> all;
    for (const Place &place : _places) {
        const Clip *clip = at(place);
        if (clip && runs(clip->state)) {
            all.push_back(word("label_and_value", {{"label", name(place)}, {"value", joined({clip->name, state_word(clip->state)})}}));
        }
    }
    return word("label_and_value", {{"label", name_or(label(), "clips")}, {"value", all.empty() ? word("nothing_plays") : joined(all)}});
}

Extent ClipGrid::measure(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int rows = static_cast<int>(_options.scenes.size()), high = sizes::CLIP.of(t), gap = tiny ? 1 : t.px(6);
    return {width == NATURAL ? t.metrics.column() : width, LV_MAX(1, title_height(t, !label().empty()) + (tiny ? 0 : t.fonts.small.cap + t.px(12)) + rows * (high + gap) + (_options.on_stop ? high * 7 / 10 : 0))};
}

Box ClipGrid::stop_box(int stop) const
{
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Place &place = _places[static_cast<size_t>(stop)];
    const int tracks = LV_MAX(1, static_cast<int>(_options.tracks.size())), high = sizes::CLIP.of(t), gap = tiny ? 1 : t.px(6), beside = _options.on_scene ? (tiny ? high : LV_MIN(t.px(112), bounds().w * 3 / (3 * tracks + 2))) + gap : 0;
    const int top = title_height(t, !label().empty()) + (tiny ? 0 : t.fonts.small.cap + t.px(12)), room = bounds().w - beside + gap, row = place.scene < 0 ? static_cast<int>(_options.scenes.size()) : place.scene;
    const auto x = [&](int track) { return room * track / tracks; };
    const int y = top + row * (high + gap);
    return place.track < 0 ? Box{bounds().w - beside + gap, y, beside - gap, high} : Box{x(place.track), y, x(place.track + 1) - x(place.track) - gap, place.scene < 0 ? high * 7 / 10 : high};
}

void ClipGrid::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Face &small = t.fonts.small;
    const int at = focused_stop(), title = title_height(t, !label().empty());
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    if (title) {
        const bool on_clip = at >= 0 && at < stops() && _places[static_cast<size_t>(at)].track >= 0 && _places[static_cast<size_t>(at)].scene >= 0;
        paint_title(p, label(), on_clip ? state_word(state_at(_places[static_cast<size_t>(at)])) : std::string(), bounds().w, behind());
    }
    if (_places.empty()) {
        p.text(small, word("none"), {0, title, bounds().w, small.cap + 2}, Align::Left, muted);
        return;
    }
    for (int i = 0; i < stops(); i++) {
        const Place &place = _places[static_cast<size_t>(i)];
        const Box box = stop_box(i);
        const int radius = stop_radius(i), line = tiny ? 1 : LV_MAX(1, t.px(2)), icon = tiny ? 7 : LV_MIN(t.icon(Size::Small) * 8 / 10, box.h * 6 / 10);
        const bool pressed = (state() & PRESSED) && pressed_stop() == i;
        if (!tiny && place.scene == 0 && place.track >= 0) {
            p.text(small, called(_options.tracks[static_cast<size_t>(place.track)]), {box.x, title, box.w, small.cap + 2}, Align::Center, muted);
        }
        if (place.track < 0 || place.scene < 0) {       // A button for all of them
            Look look = control_look(t, bit ? Variant::Outline : Variant::Soft, Tone::Neutral, pressed ? PRESSED : 0, behind());
            look.deep = false;
            p.box(box, radius, look);
            const bool words = !tiny && place.track < 0 && box.w > icon + t.px(36);
            paint_sign(p, place.track < 0 ? icons::play : icons::stop, words ? box.x + t.px(8) + icon / 2 : box.cx(), box.cy(), icon, look.ink);
            if (words) {
                p.text(small, called(_options.scenes[static_cast<size_t>(place.scene)]), {box.x + t.px(12) + icon, box.y, box.w - icon - t.px(16), box.h}, Align::Left, look.ink);
            }
            continue;
        }
        const Clip *clip = this->at(place);
        const ClipState state = state_at(place);
        if (state == ClipState::Empty) {
            p.frame(box, radius, bit ? 0xFFFFFF : dividing_line(t, behind()), line);
            if (_options.can_record) {
                paint_sign(p, icons::record, box.cx(), box.cy(), icon, bit ? 0xFFFFFF : muted);
            }
            continue;
        }
        const uint32_t color = state == ClipState::Recording ? t.colors().danger.color : clip->color ? *clip->color : tone_color(t, _options.tone);
        const bool lit = state == ClipState::Playing || state == ClipState::Recording;
        const CellColors look = cell_colors(t, color, lit, 1, behind());
        p.rect(box, radius, lit ? look.line : bit ? 0xFFFFFF : readable(color, behind(), 3));       // Its colour is around it also while it is silent
        p.rect(box.inset(state == ClipState::Queued && !tiny ? 2 * line : line), LV_MAX(0, radius - line), look.fill);
        static const Icon *const signs[] = {nullptr, &icons::stop, &icons::clock, &icons::play, &icons::record};
        const bool words = !tiny && !clip->name.empty() && box.w > icon + t.px(36);
        const uint32_t on_it = lit ? look.ink : bit ? 0xFFFFFF : readable(t.colors().background.on, look.fill);
        paint_sign(p, *signs[static_cast<int>(state)], words ? box.x + t.px(8) + icon / 2 : box.cx(), box.cy(), icon, on_it);
        if (words) {
            p.text(small, clip->name, {box.x + t.px(12) + icon, box.y, box.w - icon - t.px(16), box.h}, Align::Left, on_it);
        }
        if (pressed) {
            p.frame(box.inset(line), LV_MAX(0, radius - line), on_it, tiny ? 1 : t.px(3));
        }
    }
    (void)ink;
}

Ref<ClipGrid> clip_grid(lv_obj_t *parent, ClipGridOptions options)
{
    return make_with<ClipGrid>(parent, std::move(options));
}

// --- ScaleChooser -------------------------------------------------------------------------------------------------

ScaleChooser::ScaleChooser(lv_obj_t *parent, ScaleChooserOptions options) : Component(parent, id_or(options.id, options.label, "scale"), options.label), _options(std::move(options))
{
    std::vector<std::string> known;
    for (const musical::Mode &one : musical::modes()) {
        if (_options.modes.empty() || std::find(_options.modes.begin(), _options.modes.end(), one.id) != _options.modes.end()) {
            known.push_back(one.id);
        }
    }
    _options.modes = known.empty() ? std::vector<std::string>{"major"} : known;
    _options.root = LV_CLAMP(0, _options.root, 11);
    _options.mode = _options.modes[static_cast<size_t>(mode_at())];
    set_width(_options.width);
}

int ScaleChooser::mode_at() const
{
    const auto found = std::find(_options.modes.begin(), _options.modes.end(), _options.mode);
    return found == _options.modes.end() ? 0 : static_cast<int>(found - _options.modes.begin());
}

void ScaleChooser::restyled()
{
    if (_root) {
        return;
    }
    show_overflow(obj());
    static const char *const ROOTS[] = {"c", "c-sharp", "d", "d-sharp", "e", "f", "f-sharp", "g", "g-sharp", "a", "a-sharp", "b"};
    const std::string name = name_or(label(), "scale_chooser");
    WheelOptions root, mode;
    for (int i = 0; i < 12; i++) {
        root.items.push_back(pitch_word(i, _options.flats)), root.ids.push_back(ROOTS[i]);
    }
    for (const std::string &one : _options.modes) {
        std::string dashed = one;
        std::replace(dashed.begin(), dashed.end(), '_', '-');
        mode.items.push_back(word("mode_" + one)), mode.ids.push_back(dashed);
    }
    root.label = word("label_and_part", {{"label", name}, {"part", word("part_root")}}), mode.label = word("label_and_part", {{"label", name}, {"part", word("part_mode")}});
    root.id = id() + "-root", mode.id = id() + "-mode";
    root.chosen = _options.root, mode.chosen = mode_at();
    root.loops = true;
    root.rows = mode.rows = _options.rows;
    root.width = mode.width = 1;                        // measure() says it
    root.on_change = [this](int i) { put(i, _options.mode); }, mode.on_change = [this](int i) { put(_options.root, _options.modes[static_cast<size_t>(i)]); };
    _root = wheel(obj(), std::move(root)), _mode = wheel(obj(), std::move(mode));
    _root->without_time(), _mode->without_time();
    enabled_changed();
}

void ScaleChooser::enabled_changed()
{
    for (const Ref<Wheel> &one : {_root, _mode}) {
        if (one) {
            one->set_enabled(enabled(), why_disabled());
        }
    }
}

void ScaleChooser::put(int root, const std::string &mode)
{
    if (!_showing && set(root, mode)) {
        call(_options.on_change, _options.root, _options.mode);
    }
}

bool ScaleChooser::set(int root, const std::string &mode)
{
    if (root < 0 || root > 11 || std::find(_options.modes.begin(), _options.modes.end(), mode) == _options.modes.end()) {
        return false;
    }
    _options.root = root, _options.mode = mode;
    _showing = true;
    if (_root && _mode) {
        _root->choose(root), _mode->choose(mode_at());
    }
    _showing = false;
    invalidate();
    changed();
    return true;
}

std::vector<int> ScaleChooser::notes() const
{
    return musical::notes_of(_options.root, *musical::mode_named(_options.mode));
}

std::string ScaleChooser::value() const
{
    std::string name = musical::name_of(_options.root, MiddleC::C3, _options.flats);
    name.erase(name.find('-'));                         // Its octave
    return name + " " + _options.mode;
}

void ScaleChooser::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.label = word("label_and_value", {{"label", name_or(label(), "scale_chooser")}, {"value", value()}});
    to.push_back(std::move(one));
}

Result ScaleChooser::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Set && operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    if (operation.op == Op::Invoke && operation.option.empty()) {
        stage()->turn_to(_root.get(), 0);
        return Result::Done;
    }
    const size_t space = operation.option.find(' ');
    const std::optional<int> root = space == std::string::npos || !space || (operation.option[0] >= '0' && operation.option[0] <= '9') ? std::nullopt : musical::parse_note(operation.option.substr(0, space) + "3", MiddleC::C3);
    const std::string before = value();
    if (!root || !set(in_octave(*root), operation.option.substr(space + 1))) {
        return Result::BadArguments;
    }
    if (value() != before) {
        call(_options.on_change, _options.root, _options.mode);
    }
    return Result::Done;
}

std::string ScaleChooser::reads() const
{
    std::vector<std::string> all;
    for (int i = 0; i < 12; i++) {                      // From the root on
        if (musical::in_scale(_options.root + i, _options.root, *musical::mode_named(_options.mode))) {
            all.push_back(pitch_word(_options.root + i, _options.flats));
        }
    }
    const std::string is = word("name_and_value", {{"name", pitch_word(_options.root, _options.flats)}, {"value", word("mode_" + _options.mode)}});
    return word("label_and_value", {{"label", name_or(label(), "scale_chooser")}, {"value", joined({is, joined(all)})}});
}

Extent ScaleChooser::measure(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    width = width == NATURAL ? t.metrics.column() : width;
    const int head = title_height(t, !label().empty()) + (label().empty() || tiny ? 0 : t.px(10)), gap = tiny ? 2 : t.px(8), root = (width - gap) * 28 / 100;
    if (_root && _mode && _root->obj() && _mode->obj()) {
        _root->set_width(root), _mode->set_width(width - gap - root);
        lv_obj_set_pos(_root->obj(), 0, head), lv_obj_set_pos(_mode->obj(), root + gap, head);
    }
    return {width, head + _options.rows * wheel_pitch(t) + (tiny ? 2 : t.px(14)) + sizes::SCALE_KEYS.of(t)};
}

void paint_scale(Painter &p, Box box, const std::vector<int> &notes, int root, uint32_t behind)
{
    const Theme &t = p.theme;
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const KeyColors look = key_colors(t, behind);
    for (int i = 0; i < 12; i++) {                      // Twelve beside each other, as black ones would be too narrow
        const int left = box.x + box.w * i / 12, right = box.x + box.w * (i + 1) / 12, gap = tiny ? 1 : t.px(3);
        const Box one = {left, box.y, right - left - gap, box.h};
        const bool black = musical::is_black(i), in = among(notes, i);
        p.rect(one, tiny ? 0 : t.px(4), bit ? 0xFFFFFF : black ? look.black : look.white);
        if (bit && black) {
            p.rect(one.inset(1), 0, 0);
        } else if (black) {
            p.frame(one, t.px(4), look.line, 1);
        }
        if (in) {
            const int dot = tiny ? 1 : LV_MIN(t.px(7), one.w / 3);
            const uint32_t color = bit ? (black ? 0xFFFFFF : 0) : black ? look.mark_black : look.mark_white;
            in_octave(root) == i ? p.rect({one.cx() - dot, one.cy() - dot * 2, 2 * dot + 1, 4 * dot + 1}, 0, color) : p.disc(one.cx(), one.cy(), dot, color);         // The root is a bar
        }
    }
}

void ScaleChooser::paint(Painter &p)
{
    const Theme &t = theme();
    if (!label().empty()) {
        paint_title(p, label(), {}, bounds().w, behind());
    }
    const int high = sizes::SCALE_KEYS.of(t);
    paint_scale(p, {0, bounds().h - high, bounds().w, high}, notes(), _options.root, behind());
}

Ref<ScaleChooser> scale_chooser(lv_obj_t *parent, ScaleChooserOptions options)
{
    return make_with<ScaleChooser>(parent, std::move(options));
}

} // namespace arx
