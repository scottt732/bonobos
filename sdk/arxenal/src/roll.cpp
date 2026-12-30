#include "../playing.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace arx {

static constexpr float CLOSEST = 16;            // Times
static constexpr int CLOSER_STEPS = 8;          // Of the dial, from all of it to there

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

static std::string name_or(const std::string &label, const char *what)
{
    return label.empty() ? word(what) : label;
}

static Travel closer()
{
    return Travel(1, CLOSEST, 0.1f, ScaleKind::Log, CLOSER_STEPS);
}

PianoRoll::PianoRoll(lv_obj_t *parent, PianoRollOptions options) : Component(parent, id_or(options.id, options.label, "roll"), options.label), _options(std::move(options))
{
    _options.from = LV_CLAMP(0, _options.from, musical::NOTES - 1);
    _options.to = LV_CLAMP(_options.from, _options.to, musical::NOTES - 1);
    _options.snap = _options.snap > 0 && std::isfinite(_options.snap) ? _options.snap : 0.25f;
    _length = std::isfinite(_options.length) ? _options.length : 0;
    _options.length = LV_MAX(_options.snap, _length);
    _options.bar = LV_MAX(1, _options.bar);
    _low = _options.view_notes;
    _selected = _options.selected;
    fit_view();
    put_notes(std::vector<RollNote>(_options.notes));
    set_width(_options.width);
    set_touchable(true);
}

// From the first on, and from the lowest where several begin together. Those that are the same in both stay as they were
static void in_order(std::vector<RollNote> &notes)
{
    std::stable_sort(notes.begin(), notes.end(), [](const RollNote &a, const RollNote &b) { return a.at < b.at || (a.at == b.at && a.note < b.note); });
}

static bool same(const RollNote &a, const RollNote &b)
{
    return a.note == b.note && a.at == b.at && a.length == b.length && a.velocity == b.velocity;
}

static const RollNote *in(const std::vector<RollNote> &notes, const std::string &id)
{
    for (const RollNote &one : notes) {
        if (one.id == id) {
            return &one;
        }
    }
    return nullptr;
}

int PianoRoll::find(const std::string &id) const
{
    for (int i = 0; i < count(); i++) {
        if (note(i).id == id) {
            return i;
        }
    }
    return -1;
}

bool PianoRoll::is_selected(const std::string &id) const
{
    return std::find(_options.selected.begin(), _options.selected.end(), id) != _options.selected.end();
}

RollNote PianoRoll::fit(RollNote one, bool may_be_nothing) const
{
    // One that is shorter than the grid stays so: the grid says how far a hand goes, and not what a note is
    const float least = std::isfinite(one.length) && one.length > 0 ? LV_MIN(one.length, _options.snap) : _options.snap;
    one.note = LV_CLAMP(_options.from, one.note, _options.to);
    one.at = LV_CLAMP(0.0f, std::isfinite(one.at) ? one.at : 0, _options.length - least);
    one.length = LV_CLAMP(may_be_nothing ? 0.0f : least, std::isfinite(one.length) ? one.length : least, _options.length - one.at);
    one.velocity = LV_CLAMP(1, one.velocity, 127);
    return one;
}

RollNote PianoRoll::stays(RollNote one, const RollNote &was) const
{
    if (one.at == was.at && one.length > was.length) {
        one.length = LV_MAX(was.length, LV_MIN(one.length, _options.length - one.at));
    }
    return one;
}

void PianoRoll::name_them()
{
    for (RollNote &one : _options.notes) {
        while (one.id.empty()) {
            const std::string id = "note-" + std::to_string(++_count);
            one.id = find(id) >= 0 ? "" : id;
        }
    }
    _endings = "-add -remove";
    if (_options.tools) {
        _endings += " -split -change -zoom -zoom-notes";
        return;
    }
    for (const RollNote &one : _options.notes) {
        for (const char *what : {"-at", "-pitch", "-length", "-velocity"}) {
            _endings += _options.velocities || std::string(what) != "-velocity" ? " -" + one.id + what : "";
        }
    }
}

void PianoRoll::put_notes(std::vector<RollNote> notes)
{
    const std::vector<RollNote> before = _options.notes;
    const bool made = !_endings.empty();
    std::vector<std::string> ids;
    for (const RollNote &one : notes) {
        ids.push_back(one.id);
    }
    std::sort(ids.begin(), ids.end());
    const bool twice = std::adjacent_find(ids.begin(), ids.end(), [](const std::string &a, const std::string &b) { return !a.empty() && a == b; }) != ids.end();
    for (size_t i = 0; i < notes.size(); i++) {         // Two with one id would be one to others
        for (size_t k = 0; twice && k < i; k++) {
            notes[i].id = notes[i].id == notes[k].id ? std::string() : notes[i].id;
        }
        notes[i] = fit(notes[i], false);
    }
    _options.notes = std::move(notes);
    name_them();
    in_order(_options.notes);
    _options.selected = there(_selected);
    if (made) {
        const int add = static_cast<int>(before.size());
        stage()->rearranged(*this, [&](int stop) { return stop >= add ? count() + stop - add : stop >= 0 ? find(before[static_cast<size_t>(stop)].id) : -1; });
    }
}

void PianoRoll::set_notes(std::vector<RollNote> notes)
{
    if (waits(0, [this, notes] { set_notes(notes); })) {
        return;                                         // The notes are one thing, and a finger is changing them
    }
    // An app that says again what it was told says nothing new. If it says something else, that isn't the person's doing: what they do from here on is
    bool others = false;
    for (const RollNote &one : _options.notes) {
        const RollNote *now = in(notes, one.id);
        others = others || (one.length > 0 && (!now || !same(*now, one)));
    }
    others = others || std::any_of(notes.begin(), notes.end(), [&](const RollNote &one) { return find(one.id) < 0; });
    put_notes(std::move(notes));
    if (_editing && others) {
        _start = _options.notes;
    }
}

void PianoRoll::sort()
{
    put_notes(std::vector<RollNote>(_options.notes));
}

void PianoRoll::set_playhead(Maybe at)
{
    _options.playhead = at;
    invalidate();
}

void PianoRoll::set_loop(Maybe from, Maybe to)
{
    _options.loop_from = from, _options.loop_to = to;
    invalidate();
}

void PianoRoll::set_snap(float snap)
{
    snap = snap > 0 && std::isfinite(snap) ? snap : 0.25f;
    if (snap != _options.snap) {
        _options.snap = snap;                           // Notes that are there stay where they are
        _options.length = LV_MAX(snap, _length);
        fit_view();
        invalidate();
        changed();
    }
}

// Those of them that there are, each once
std::vector<std::string> PianoRoll::there(const std::vector<std::string> &ids) const
{
    std::vector<std::string> all;
    for (const std::string &id : ids) {
        if (find(id) >= 0 && std::find(all.begin(), all.end(), id) == all.end()) {
            all.push_back(id);
        }
    }
    return all;
}

void PianoRoll::select(std::vector<std::string> ids)
{
    std::vector<std::string> now = there(ids);
    _selected = std::move(ids);
    if (now != _options.selected) {
        _options.selected = std::move(now);
        invalidate();
        changed();
    }
}

void PianoRoll::pick(std::vector<std::string> ids)
{
    const std::vector<std::string> before = _options.selected;
    select(std::move(ids));
    if (_options.selected != before) {
        const std::vector<std::string> now = _options.selected;
        call(_options.on_select, now);
    }
}

// --- What is done to them -----------------------------------------------------------------------------------------

void PianoRoll::begin_edit()
{
    if (!std::exchange(_editing, true)) {
        _start = _options.notes;
    }
}

void PianoRoll::end_edit()
{
    if (!std::exchange(_editing, false)) {
        return;
    }
    RollEdit edit;
    for (const RollNote &one : _start) {
        const RollNote *now = in(_options.notes, one.id);
        if (!now || !same(*now, one)) {
            edit.ids.push_back(one.id), edit.before.push_back(one);
            if (now) {
                edit.after.push_back(*now);
            }
        }
    }
    for (const RollNote &one : _options.notes) {
        if (!in(_start, one.id)) {
            edit.ids.push_back(one.id), edit.after.push_back(one);
        }
    }
    _start.clear();
    if (!edit.ids.empty()) {
        call(_options.on_edit, edit);
    }
}

void PianoRoll::tell()
{
    std::vector<RollNote> all = _options.notes;
    all.erase(std::remove_if(all.begin(), all.end(), [](const RollNote &one) { return one.length <= 0; }), all.end());      // It is there only for the hand that holds it
    in_order(all);
    outdated();
    call(_options.on_change, all);
}

bool PianoRoll::put(int index, RollNote to, bool may_be_nothing)
{
    to = fit(stays(std::move(to), note(index)), may_be_nothing);
    if (same(to, note(index))) {
        return false;
    }
    note(index) = std::move(to);
    invalidate();
    changed();
    tell();
    return true;
}

std::vector<std::string> PianoRoll::with(const std::string &id) const
{
    return is_selected(id) ? _options.selected : std::vector<std::string>{id};
}

// Several keep their distances: they go as far as the first of them can
bool PianoRoll::shift(const std::vector<std::string> &ids, const std::vector<RollNote> &from, const Shift &by)
{
    float earliest = _options.length, room = _options.length;
    int lowest = _options.to, highest = _options.from;
    for (const std::string &id : ids) {
        if (const RollNote *one = in(from, id)) {
            earliest = LV_MIN(earliest, one->at), room = LV_MIN(room, _options.length - one->at - LV_MIN(one->length, _options.length));
            lowest = LV_MIN(lowest, one->note), highest = LV_MAX(highest, one->note);
        }
    }
    const float at = LV_CLAMP(-earliest, by.at, LV_MAX(0.0f, room)), start = LV_MAX(-earliest, by.start);
    const int pitch = LV_CLAMP(LV_MIN(0, _options.from - lowest), by.note, LV_MAX(0, _options.to - highest));
    const auto exact = [](double number) { return static_cast<float>(std::round(number * 1e6) / 1e6); };       // 0.1 and 0.2 are 0.3
    bool other = false;
    for (const std::string &id : ids) {
        const RollNote *was = in(from, id);
        const int index = find(id);
        if (!was || index < 0) {
            continue;
        }
        RollNote to = *was;
        const float first = LV_MIN(start, was->length);                 // Its beginning goes no further than its end
        to.at = exact(static_cast<double>(was->at) + static_cast<double>(at) + static_cast<double>(first));
        to.length = exact(static_cast<double>(was->length) - static_cast<double>(first) + static_cast<double>(by.length));
        to.note = was->note + pitch;
        to.velocity = was->velocity + by.velocity;
        to = fit(stays(std::move(to), note(index)), true);
        if (!same(to, note(index))) {
            note(index) = std::move(to);
            other = true;
        }
    }
    if (other) {
        invalidate();
        changed();
        tell();
    }
    return other;
}

// After the last one, or after those that are selected, as high and as long as the last of them
RollNote PianoRoll::next() const
{
    RollNote one;
    one.note = LV_CLAMP(_options.from, 60, _options.to);
    const RollNote *last = count() ? &note(count() - 1) : nullptr;
    for (const RollNote &each : _options.notes) {
        last = is_selected(each.id) ? &each : last;
    }
    if (last) {
        one = *last;
        one.id.clear();
        one.at = last->at + last->length;
        if (one.at >= _options.length - _options.snap / 2) {
            one.at = 0;
        }
    }
    return fit(one, false);
}

std::string PianoRoll::add(RollNote one)
{
    one.id.clear();
    std::vector<RollNote> all = _options.notes;
    all.push_back(fit(std::move(one), false));
    std::vector<std::string> before;
    for (const RollNote &note : _options.notes) {
        before.push_back(note.id);
    }
    put_notes(std::move(all));
    changed();
    for (const RollNote &note : _options.notes) {
        if (std::find(before.begin(), before.end(), note.id) == before.end()) {
            return note.id;
        }
    }
    return {};
}

bool PianoRoll::remove_notes(const std::vector<std::string> &ids)
{
    if (ids.empty() || std::any_of(ids.begin(), ids.end(), [&](const std::string &id) { return find(id) < 0; })) {
        return false;
    }
    const Ref<PianoRoll> self(this);
    begin_edit();
    std::vector<RollNote> all = _options.notes;
    all.erase(std::remove_if(all.begin(), all.end(), [&](const RollNote &one) { return std::find(ids.begin(), ids.end(), one.id) != ids.end(); }), all.end());
    put_notes(std::move(all));
    changed();
    tell();
    if (self) {
        end_edit();
    }
    return true;
}

// The first half stays what it was, and the second is a new one
bool PianoRoll::split(const std::vector<std::string> &ids, Maybe at)
{
    if (ids.empty() || std::any_of(ids.begin(), ids.end(), [&](const std::string &id) { return find(id) < 0; })) {
        return false;
    }
    const Ref<PianoRoll> self(this);
    std::vector<RollNote> all = _options.notes, more;
    for (RollNote &one : all) {
        if (std::find(ids.begin(), ids.end(), one.id) == ids.end()) {
            continue;
        }
        const float end = one.at + one.length;
        float cut = at && std::isfinite(*at) ? *at : units::rounded(one.at + one.length / 2, _options.snap);
        cut = cut <= one.at ? cut + (at ? 0 : _options.snap) : cut;
        if (cut - one.at < _options.snap * 0.999f || end - cut < _options.snap * 0.999f) {
            continue;
        }
        RollNote second = one;
        second.id.clear();
        second.at = cut, second.length = end - cut;
        one.length = cut - one.at;
        more.push_back(std::move(second));
    }
    if (more.empty()) {
        return true;                                    // Nothing was long enough
    }
    begin_edit();
    all.insert(all.end(), more.begin(), more.end());
    put_notes(std::move(all));
    changed();
    tell();
    if (self) {
        end_edit();
    }
    return true;
}

// --- The dial -----------------------------------------------------------------------------------------------------

bool PianoRoll::holds() const
{
    const int stop = stage() && stage()->focused() == this ? stage()->focused_stop() : -1;
    return stop < 0 ? count() > 0 && !_several : stop < count() ? !_several : stop > count() + 1 + Remove;
}

void PianoRoll::taken()
{
    _part = 0;
    const int stop = stage()->focused_stop();
    if (stop < count()) {
        begin_edit();
        if (_options.tools && !is_selected(note(stop).id)) {
            pick({note(stop).id});
        }
    }
}

bool PianoRoll::next_part()
{
    return stage()->focused_stop() < count() && ++_part < (_options.velocities ? 4 : 3);
}

void PianoRoll::stop_reached(int stop)
{
    if (stop < count()) {
        show_note(stop);
    }
}

void PianoRoll::activate(int stop)
{
    const Ref<PianoRoll> self(this);
    if (stop < count()) {                               // It selects several
        std::vector<std::string> ids = _options.selected;
        const std::string id = note(stop).id;
        const auto there = std::find(ids.begin(), ids.end(), id);
        there == ids.end() ? void(ids.push_back(id)) : void(ids.erase(there));
        pick(std::move(ids));
        return;
    }
    if (stop == count()) {
        begin_edit();                                   // What is done to it before it is let go of belongs to that
        const std::string id = add(next());
        if (_several) {
            _several = false;
        }
        const int at = find(id);
        if (at >= 0) {
            take_dial(at, true);
        }
        if (self) {
            invalidate();
            tell();
        }
        if (self && !held()) {
            end_edit();
        }
        return;
    }
    const std::vector<std::string> ids = _options.selected;
    switch (stop - count() - 1) {
    case Several:
        _several = !_several;
        invalidate();
        break;
    case Split: split(ids, _options.playhead && std::any_of(ids.begin(), ids.end(), [&](const std::string &id) {
        const RollNote *one = in(_options.notes, id);
        return one && *_options.playhead > one->at && *_options.playhead < one->at + one->length;
    }) ? Maybe(units::rounded(*_options.playhead, _options.snap)) : Maybe()); break;
    case Remove: remove_notes(ids); break;
    default: break;
    }
}

void PianoRoll::turned(int steps)
{
    const int at = stage()->focused_stop();
    steps = LV_CLAMP(-1000, steps, 1000);
    if (at > count()) {
        const bool notes = at - count() - 1 == CloserNotes;
        const Travel way = closer();
        const float now = notes ? _options.zoom_notes : _options.zoom, to = way.moved(now, steps);
        // What is in the middle stays there, or the note that was selected
        const RollNote *kept = _options.selected.empty() ? nullptr : in(_options.notes, _options.selected[0]);
        const float middle = kept ? kept->at + kept->length / 2 : _options.view + shown() / 2;
        const int middle_note = kept ? kept->note : _low + rows() / 2;
        notes ? view_from(_options.zoom, _options.view, to, middle_note - to_whole(static_cast<float>(_options.to - _options.from + 1) / to / 2)) : view_from(to, middle - _options.length / to / 2, _options.zoom_notes, _low);
        return;
    }
    if (at < 0 || at >= count()) {
        return;
    }
    const RollNote &now = note(at);
    const std::vector<std::string> ids = with(now.id);
    if (ids.size() < 2) {
        RollNote to = now;
        if (_part == 0) {
            to.at = units::stepped(to.at, _options.snap, steps);
        } else if (_part == 1) {
            to.note = LV_CLAMP(_options.from, to.note + steps, _options.to);
        } else if (_part == 2) {
            to.length = units::stepped(to.length, _options.snap, steps);
        } else {
            to.velocity += steps;
        }
        const Ref<PianoRoll> self(this);
        put(at, std::move(to), true);
        if (self && has_dial()) {
            show_note(stage()->focused_stop());
        }
        return;
    }
    Shift by;
    by.at = _part == 0 ? units::stepped(now.at, _options.snap, steps) - now.at : 0;
    by.note = _part == 1 ? steps : 0;
    by.length = _part == 2 ? units::stepped(now.length, _options.snap, steps) - now.length : 0;
    by.velocity = _part == 3 ? steps : 0;
    const std::vector<RollNote> from = _options.notes;
    shift(ids, from, by);
}

// What is nothing by now is gone, and the others are in their order again. Then the app hears of all of it as one
void PianoRoll::let_go()
{
    for (int i = count(); i-- > 0;) {
        if (note(i).length <= 0) {
            _options.notes.erase(_options.notes.begin() + i);
            stage()->rearranged(*this, [&](int stop) { return stop == i ? -1 : stop > i ? stop - 1 : stop; });
        }
    }
    sort();
    end_edit();
}

// --- What shows ---------------------------------------------------------------------------------------------------

int PianoRoll::rows() const
{
    return LV_CLAMP(1, to_whole(static_cast<float>(_options.to - _options.from + 1) / _options.zoom_notes), _options.to - _options.from + 1);
}

void PianoRoll::fit_view()
{
    _options.zoom = within(1, _options.zoom, CLOSEST, 1), _options.zoom_notes = within(1, _options.zoom_notes, CLOSEST, 1);
    _options.view = within(0, _options.view, _options.length - shown(), 0);
    _low = LV_CLAMP(_options.from, _low, _options.to - rows() + 1);
    _options.view_notes = _low;
}

void PianoRoll::set_view(float zoom, float view, float zoom_notes, int view_notes)
{
    if (!waits(1, [this, zoom, view, zoom_notes, view_notes] { set_view(zoom, view, zoom_notes, view_notes); })) {       // A finger that moves it has it, and not the notes
        look_at(zoom, view, zoom_notes, view_notes);
    }
}

void PianoRoll::look_at(float zoom, float view, float zoom_notes, int view_notes)
{
    _options.zoom = within(1, zoom, CLOSEST, _options.zoom), _options.view = view, _options.zoom_notes = within(1, zoom_notes, CLOSEST, _options.zoom_notes), _low = view_notes;
    fit_view();
    invalidate();
    changed();
}

void PianoRoll::view_from(float zoom, float view, float zoom_notes, int low)
{
    const PianoRollOptions &o = _options;
    const float before[] = {o.zoom, o.view, o.zoom_notes, static_cast<float>(_low)};
    look_at(zoom, view, zoom_notes, low);
    if (before[0] != o.zoom || before[1] != o.view || before[2] != o.zoom_notes || before[3] != static_cast<float>(_low)) {
        outdated(1);
        call(_options.on_view, _options.zoom, _options.view, _options.zoom_notes, _low);
    }
}

void PianoRoll::show_note(int index)
{
    if (index < 0 || index >= count()) {
        return;
    }
    const RollNote &one = note(index);
    float view = _options.view;
    if (one.at < view || one.at + LV_MIN(one.length, shown() / 2) > view + shown()) {
        view = std::floor((one.at - shown() / 8) / _options.snap) * _options.snap;
    }
    const int low = one.note < _low ? one.note : one.note >= _low + rows() ? one.note - rows() + 1 : _low;
    if (view != _options.view || low != _low) {
        view_from(_options.zoom, view, _options.zoom_notes, low);
    }
}

// --- Words, and others --------------------------------------------------------------------------------------------

std::string PianoRoll::words(const RollNote &one) const
{
    return word("roll_note", {{"note", note_text(one.note, _options.middle_c, _options.flats)}, {"at", number_text(one.at + 1, _options.snap)}, {"length", number_text(one.length, _options.snap)}});
}

std::string PianoRoll::reads() const
{
    std::vector<std::string> all;
    for (const RollNote &one : _options.notes) {
        all.push_back(joined({words(one), is_selected(one.id) ? word("roll_selected") : std::string()}));
    }
    return word("label_and_value", {{"label", name_or(label(), "roll")}, {"value", all.empty() ? word("no_points") : sentences(all)}});
}

void PianoRoll::describe(std::vector<Affordance> &to) const
{
    const std::string name = name_or(label(), "roll");
    Affordance list = about(Kind::List);
    list.label = name;
    for (const RollNote &one : _options.notes) {
        list.items.push_back({one.id, words(one), is_selected(one.id)});
    }
    list.total = count();
    list.focused = stage()->focused() == this && stage()->focused_stop() < count() ? stage()->focused_stop() : -1;
    to.push_back(std::move(list));
    for (const RollNote &note : _options.notes) {
        if (_options.tools) {
            break;                                      // There may be hundreds of them
        }
        const std::string which = word("label_and_part", {{"label", name}, {"part", words(note)}});
        const auto range = [&](const char *ending, const char *part, float value, float min, float max, float step) {
            Affordance one = about(Kind::Range);
            one.id += "-" + note.id + ending;
            one.label = word("label_and_part", {{"label", which}, {"part", word(part)}});
            one.value = value, one.min = min, one.max = max, one.step = step;
            one.changed = false, one.now.clear();       // The list says so
            to.push_back(std::move(one));
        };
        range("-at", "part_at", note.at, 0, _options.length - LV_MIN(note.length > 0 ? note.length : _options.snap, _options.snap), _options.snap);
        range("-pitch", "part_pitch", static_cast<float>(note.note), static_cast<float>(_options.from), static_cast<float>(_options.to), 1);
        to.back().says = note_text(note.note, _options.middle_c, _options.flats);
        range("-length", "part_length", note.length, LV_MIN(note.length, _options.snap), _options.length - note.at, _options.snap);
        if (_options.velocities) {
            range("-velocity", "part_velocity", static_cast<float>(note.velocity), 1, 127, 1);
        }
    }
    const auto action = [&](const char *ending, const char *what, bool of_notes) {
        Affordance one = about(Kind::Action);
        one.id += ending;
        one.label = word("label_and_part", {{"label", name}, {"part", word(what)}});
        one.choose_from = of_notes && !_options.tools ? id() : std::string();       // With tools it is a text of several ids, and the list is there anyway
        one.enabled = one.enabled && (!of_notes || count());
        one.changed = false, one.now.clear();
        to.push_back(std::move(one));
    };
    action("-add", "part_add", false), action("-remove", "part_remove", true);
    if (_options.tools) {
        action("-split", "part_split", true), action("-change", "part_change", true);
        for (const bool notes : {false, true}) {
            Affordance one = about(Kind::Range);
            const Travel way = closer();
            one.id += notes ? "-zoom-notes" : "-zoom";
            one.label = word("label_and_part", {{"label", name}, {"part", word(notes ? "part_zoom_notes" : "part_zoom")}});
            one.value = notes ? _options.zoom_notes : _options.zoom, one.min = way.min(), one.max = way.max(), one.scale = way.scale(), one.steps = way.steps(), one.at = way.at(one.value), one.standard = 1.0f;
            one.changed = false, one.now.clear();
            one.passing = true;
            to.push_back(std::move(one));
        }
    }
}

static std::vector<std::string> pieces(const std::string &text, char between)
{
    std::vector<std::string> all;
    std::string one;
    for (const char letter : text + between) {
        if (letter != between) {
            one += letter;
        } else if (!one.empty()) {
            all.push_back(std::exchange(one, {}));
        }
    }
    return all;
}

static bool number_in(const std::string &text, float &into)
{
    char *end = nullptr;
    into = strtof(text.c_str(), &end);
    return !text.empty() && text[0] != ' ' && !*end && std::isfinite(into);
}

// "note-1 note-4: at +0.5, note -2, length 1, velocity 90". With a sign it is so much more or less, and without one it is that. Where one begins and how high it is can be said that way for one note only: several would be on
// top of each other
bool PianoRoll::change(const std::string &how, Result &gives)
{
    const size_t colon = how.find(':');
    const std::vector<std::string> ids = pieces(how.substr(0, colon), ' ');
    gives = Result::BadArguments;
    if (colon == std::string::npos || ids.empty()) {
        return false;
    }
    if (std::any_of(ids.begin(), ids.end(), [&](const std::string &id) { return find(id) < 0; })) {
        gives = Result::UnknownOption;
        return false;
    }
    std::vector<RollNote> from = _options.notes;
    Shift by;
    int parts = 0;
    for (const std::string &part : pieces(how.substr(colon + 1), ',')) {
        const std::vector<std::string> both = pieces(part, ' ');
        float value = 0;
        const bool more = both.size() == 2 && (both[1][0] == '+' || both[1][0] == '-');
        std::string text = both.size() == 2 ? both[1] : std::string();
        text = more && text[0] == '+' ? text.substr(1) : text;
        std::optional<int> pitch = both.size() == 2 && !more ? musical::parse_note(text, _options.middle_c) : std::nullopt;
        const std::string what = both.empty() ? std::string() : both[0];
        const bool named = what == "note" && pitch;
        if (both.size() != 2 || (!named && !number_in(text, value)) || (!more && ids.size() > 1 && (what == "at" || what == "note"))) {
            return false;
        }
        parts++;
        const RollNote &first = *in(from, ids[0]);
        if (what == "at") {                             // Beats count from 1, as in what is added
            if (!more && (value < 1 || value >= _options.length + 1)) {
                return false;
            }
            by.at = more ? value : value - 1 - first.at;
        } else if (what == "note") {
            if (value != std::floor(value) || std::fabs(value) > 127 || (!more && (!pitch || *pitch < _options.from || *pitch > _options.to))) {
                return false;
            }
            by.note = more ? static_cast<int>(value) : *pitch - first.note;
        } else if (what == "length") {
            if (!more && value <= 0) {
                return false;
            }
            by.length = more ? value : 0;
            for (RollNote &one : from) {
                one.length = !more && std::find(ids.begin(), ids.end(), one.id) != ids.end() ? value : one.length;
            }
        } else if (what == "velocity") {
            if (value != std::floor(value) || std::fabs(value) > 127 || (!more && value < 1)) {
                return false;
            }
            by.velocity = more ? static_cast<int>(value) : 0;
            for (RollNote &one : from) {
                one.velocity = !more && std::find(ids.begin(), ids.end(), one.id) != ids.end() ? static_cast<int>(value) : one.velocity;
            }
        } else {
            return false;
        }
    }
    if (!parts) {
        return false;
    }
    gives = Result::Done;
    const Ref<PianoRoll> self(this);
    begin_edit();
    shift(ids, from, by);
    if (!self) {
        return true;
    }
    if (std::any_of(_options.notes.begin(), _options.notes.end(), [](const RollNote &one) { return one.length <= 0; })) {      // It never removes one
        for (RollNote &one : _options.notes) {
            one.length = one.length <= 0 ? _options.snap : one.length;
        }
        tell();
    }
    if (self && !held()) {
        sort();
        end_edit();
    }
    return true;
}

Result PianoRoll::perform(const std::string &which, const Operation &operation)
{
    if (which == id()) {
        if (operation.op != Op::Move && operation.op != Op::Focus && operation.op != Op::Select) {
            return Result::Unsupported;
        }
        const int now = stage()->focused() == this && stage()->focused_stop() < count() ? stage()->focused_stop() : -1;
        if (!count()) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        int to = -1;
        if (operation.op == Op::Select) {
            to = find(operation.option);
            if (to < 0 && (!operation.option.empty() || now < 0)) {
                return Result::UnknownOption;
            }
            to = to < 0 ? now : to;
        } else {
            to = moved_by(now, operation, count());
            if (to < 0) {
                return Result::BadArguments;
            }
            if (operation.op == Op::Move && to == now) {
                return Result::NoEffect;
            }
        }
        stage()->turn_to(this, to);
        return Result::Done;
    }
    const std::string ending = which.substr(id().size());
    if (_options.tools && (ending == "-zoom" || ending == "-zoom-notes")) {
        const bool notes = ending == "-zoom-notes";
        const Travel way = closer();
        const float now = notes ? _options.zoom_notes : _options.zoom;
        if (operation.op != Op::Nudge && operation.op != Op::Set) {
            return Result::Unsupported;
        }
        if (operation.op == Op::Set && (!operation.option.empty() || operation.value.is_there() == operation.at.has_value())) {
            return Result::BadArguments;
        }
        const float to = operation.op == Op::Nudge ? way.moved(now, operation.delta) : operation.at ? way.value(*operation.at) : way.taken(operation.value, now);
        if (operation.op == Op::Nudge && to == now) {
            return Result::NoEffect;
        }
        notes ? view_from(_options.zoom, _options.view, to, _low) : view_from(to, _options.view, _options.zoom_notes, _low);
        return Result::Done;
    }
    const bool splits = _options.tools && ending == "-split", changes = _options.tools && ending == "-change";
    if ((ending == "-add" || ending == "-remove" || splits || changes) && operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    const Ref<PianoRoll> self(this);
    if (ending == "-add") {
        RollNote one = next();
        if (!operation.option.empty()) {                // "C3 1 0.5 90": the note, the beat it begins at, from 1, how many it lasts, and how hard it is
            const std::vector<std::string> parts = pieces(operation.option, ' ');
            float at = 0, length = one.length, velocity = static_cast<float>(one.velocity);
            const std::optional<int> note = musical::parse_note(parts.empty() ? std::string() : parts[0], _options.middle_c);
            if (!note || parts.size() < 2 || parts.size() > (_options.velocities || _options.tools ? 4u : 3u) || operation.option.find("  ") != std::string::npos || operation.option.back() == ' ' || !number_in(parts[1], at) || (parts.size() > 2 && !number_in(parts[2], length)) || (parts.size() > 3 && !number_in(parts[3], velocity)) || *note < _options.from ||
                *note > _options.to || at < 1 || at >= _options.length + 1 || length <= 0 || velocity < 1 || velocity > 127) {
                return Result::BadArguments;
            }
            one.note = *note, one.at = at - 1, one.length = length, one.velocity = to_whole(velocity);
        }
        begin_edit();
        add(std::move(one));
        tell();
        if (self && !held()) {
            end_edit();
        }
        return Result::Done;
    }
    if (ending == "-remove") {
        const std::vector<std::string> ids = _options.tools ? pieces(operation.option, ' ') : std::vector<std::string>{operation.option};
        return ids.empty() || ids[0].empty() ? Result::BadArguments : remove_notes(ids) ? Result::Done : Result::UnknownOption;
    }
    if (splits) {
        std::vector<std::string> ids = pieces(operation.option, ' ');
        Maybe at;
        if (ids.size() > 2 && ids[ids.size() - 2] == "at") {
            float beat = 0;
            if (!number_in(ids.back(), beat) || beat < 1) {
                return Result::BadArguments;
            }
            at = beat - 1;
            ids.resize(ids.size() - 2);
        }
        const int before = count();
        const bool can = split(ids, at);
        return ids.empty() ? Result::BadArguments : !can ? Result::UnknownOption : self && count() == before ? Result::NoEffect : Result::Done;
    }
    if (changes) {
        Result gives = Result::Done;
        change(operation.option, gives);
        return gives;
    }
    for (int i = 0; i < count() && !_options.tools; i++) {
        for (const int what : {0, 1, 2, 3}) {
            static const char *const endings[] = {"-at", "-pitch", "-length", "-velocity"};
            if (ending != "-" + note(i).id + endings[what] || (what == 3 && !_options.velocities)) {
                continue;
            }
            if (operation.op != Op::Set && operation.op != Op::Nudge) {
                return Result::Unsupported;
            }
            if (operation.op == Op::Set && !operation.option.empty()) {
                return Result::BadArguments;
            }
            RollNote to = note(i);
            const bool set = operation.op == Op::Set;
            const auto moved = [&](float now) { return set ? units::rounded(operation.value, _options.snap) : units::stepped(now, _options.snap, operation.delta); };
            const auto whole = [&](int now) { return static_cast<int>(LV_CLAMP(0.0f, set ? static_cast<float>(operation.value) + 0.5f : static_cast<float>(now) + static_cast<float>(operation.delta), 127.0f)); };
            if (what == 0) {
                to.at = moved(to.at);
            } else if (what == 1) {
                to.note = whole(to.note);
            } else if (what == 2) {
                to.length = moved(to.length);
            } else {
                to.velocity = whole(to.velocity);
            }
            begin_edit();
            const bool other = put(i, std::move(to), false);
            if (self && !held()) {
                sort();
                end_edit();
            }
            return other || set ? Result::Done : Result::NoEffect;
        }
    }
    return Result::Unknown;
}

// --- Where things are ---------------------------------------------------------------------------------------------

Extent PianoRoll::measure(int width)
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 2 : t.px(6);
    return {width == NATURAL ? t.metrics.column() : width,
            title_height(t, true) + gap + (_options.height > 0 ? _options.height : sizes::ROLL.of(t)) + (_options.velocities ? sizes::ROLL_LANE.of(t) + gap : 0) + (_options.tools ? sizes::ROLL_TOOLS.of(t) + 2 * gap : 0)};
}

Box PianoRoll::plot() const
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 2 : t.px(6), top = title_height(t, true) + gap, side = t.metrics.tiny ? 4 : t.px(22);
    const int below = (_options.velocities ? sizes::ROLL_LANE.of(t) + gap : 0) + (_options.tools ? sizes::ROLL_TOOLS.of(t) + 2 * gap : 0);
    return {side, top, bounds().w - side, bounds().h - top - below};
}

Box PianoRoll::lane() const
{
    const Box box = plot();
    return {box.x, box.bottom() + (theme().metrics.tiny ? 2 : theme().px(6)), box.w, _options.velocities ? sizes::ROLL_LANE.of(theme()) : 0};
}

Box PianoRoll::tool_box(int tool) const
{
    const Theme &t = theme();
    const int high = sizes::ROLL_TOOLS.of(t), gap = t.metrics.tiny ? 1 : t.px(6), small = t.metrics.tiny ? 13 : t.px(52), wide = (bounds().w - 3 * small - 4 * gap) / 2;
    const int left = tool <= Remove ? tool * (small + gap) : 3 * (small + gap) + (tool - Closer) * (wide + gap);
    return {left, bounds().h - high, tool <= Remove ? small : wide, high};
}

int PianoRoll::x_of(float at) const
{
    const Box box = plot();
    return box.x + to_whole((at - _options.view) / shown() * static_cast<float>(box.w));
}

float PianoRoll::at_of(int x) const
{
    const Box box = plot();
    return _options.view + static_cast<float>(x - box.x) / static_cast<float>(LV_MAX(1, box.w)) * shown();
}

Box PianoRoll::box_of(const RollNote &one) const
{
    const Box box = plot();
    const int all = rows(), row = _low + all - 1 - one.note, top = box.y + box.h * row / all, low = box.y + box.h * (row + 1) / all;
    return {x_of(one.at), top, LV_MAX(theme().metrics.tiny ? 1 : 2, x_of(one.at + one.length) - x_of(one.at) - 1), LV_MAX(1, low - top)};
}

Box PianoRoll::in_view(Box box) const
{
    const Box all = plot();
    const int left = LV_MAX(box.x, all.x), top = LV_MAX(box.y, all.y), right = LV_MIN(box.right(), all.right()), low = LV_MIN(box.bottom(), all.bottom());
    return right <= left || low <= top ? Box{LV_CLAMP(all.x, box.x, all.right() - 1), LV_CLAMP(all.y, box.y, all.bottom() - 1), 0, 0} : Box{left, top, right - left, low - top};
}

Box PianoRoll::note_box(const std::string &id) const
{
    const int index = find(id);
    return index < 0 ? Box{} : in_view(box_of(note(index)));
}

Box PianoRoll::add_box() const
{
    const Theme &t = theme();
    const int size = title_height(t, true) - (t.metrics.tiny ? 1 : t.px(4));
    return {bounds().w - size, 0, size, size};
}

Box PianoRoll::stop_box(int stop) const
{
    if (stop > count() && _options.tools) {
        return tool_box(stop - count() - 1);
    }
    if (stop >= count() || stop < 0) {
        return add_box();
    }
    const Box box = in_view(box_of(note(stop)));
    const int more = theme().metrics.tiny ? 0 : theme().px(2);
    return Box{box.x, box.y, LV_MAX(1, box.w), LV_MAX(1, box.h)}.inset(-more);
}

int PianoRoll::under(int x, int y) const
{
    int found = -1;
    for (int i = 0; i < count() && plot().inset(-(theme().metrics.tiny ? 1 : theme().px(6))).contains(x, y); i++) {
        const Box box = in_view(box_of(note(i)));
        const bool there = box.w && box.inset(-(theme().metrics.tiny ? 1 : theme().px(6))).contains(x, y);
        found = there && (found < 0 || !box_of(note(found)).contains(x, y) || box.contains(x, y)) ? i : found;       // The one that it is on before one that it is near
    }
    return found;
}

// --- Drawing ------------------------------------------------------------------------------------------------------

void PianoRoll::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = plot(), more = add_box();
    const int at = focused_stop(), all = rows();
    const bool on_note = at >= 0 && at < count();
    const uint32_t ink = readable(t.colors().background.on, behind()), line = bit ? 0xFFFFFF : dividing_line(t, behind());
    std::string says;
    if (on_note) {
        const RollNote &one = note(at);
        says = one.length <= 0 ? word("remove") : !held() || _part == 1 ? note_text(one.note, _options.middle_c, _options.flats) : _part == 3 ? word("roll_velocity", {{"n", std::to_string(one.velocity)}})
             : word(_part == 0 ? "roll_at" : "roll_length", {{"n", number_text(_part == 0 ? one.at + 1 : one.length, _options.snap)}});
    } else if (_options.selected.size() > 1) {
        says = word("roll_n_selected", {{"n", std::to_string(_options.selected.size())}});
    } else if (at > count() && _options.tools) {        // A picture alone doesn't say it, and on a tiny screen less than elsewhere
        static const char *const names[] = {"roll_several", "part_split", "part_remove", "part_zoom", "part_zoom_notes"};
        says = word(names[at - count() - 1]);
    }
    paint_title(p, label(), says, more.x - (tiny ? 2 : t.px(8)), behind(), on_note && held());
    p.icon(icons::plus, more.cx(), more.cy(), tiny ? 7 : t.icon(Size::Small), bit ? 0xFFFFFF : readable(t.colors().primary.color, behind(), 3));
    const KeyColors keys = key_colors(t, behind());
    for (int i = 0; i < all; i++) {
        const int note = _low + all - 1 - i, top = box.y + box.h * i / all, high = box.y + box.h * (i + 1) / all - top;
        const bool black = musical::is_black(note);
        const bool light = _options.highlight.empty() ? !black : std::any_of(_options.highlight.begin(), _options.highlight.end(), [&](int one) { return ((one % 12) + 12) % 12 == note % 12; });
        if (!bit) {
            p.rect({box.x, top, box.w, high}, 0, light ? lightly_pressed(t, behind()) : behind());
        }
        p.rect({0, top, box.x - (tiny ? 1 : t.px(3)), high}, 0, black ? keys.black : keys.white);
        if (!tiny && !black && note % 12 == 0) {
            p.rect({0, top + high - 1, box.x - t.px(3), 1}, 0, keys.line);
        }
    }
    const auto line_x = [&](float quarter) { return box.x + to_whole((quarter - _options.view) / shown() * static_cast<float>(box.w - 1)); };
    // The division that notes begin on shows where there is room for it, then the beats, and the bars always
    const float each = static_cast<float>(box.w) / shown() * _options.snap;
    for (int i = 0; !tiny && !bit && each >= static_cast<float>(t.px(14)) && static_cast<float>(i) * _options.snap <= shown(); i++) {
        const float quarter = (std::ceil(_options.view / _options.snap - 0.001f) + static_cast<float>(i)) * _options.snap;
        if (std::fabs(quarter - std::round(quarter)) > 0.001f && quarter < _options.view + shown()) {
            p.rect({line_x(quarter), box.y, 1, box.h}, 0, mix(behind(), line, 55));
        }
    }
    for (int beat = static_cast<int>(std::ceil(_options.view - 0.001f)); static_cast<float>(beat) <= _options.view + shown() + 0.001f; beat++) {
        const bool bar = beat % _options.bar == 0;
        if (bar || !tiny) {
            p.rect({line_x(static_cast<float>(beat)), box.y, bar && !tiny ? LV_MAX(1, t.px(2)) : 1, box.h}, 0, bar && !bit ? readable(t.colors().outline, behind(), 2) : line);
        }
    }
    if (_options.loop_from && _options.loop_to && *_options.loop_to > *_options.loop_from) {        // Above the notes, with a line down at each end
        const int left = LV_CLAMP(box.x, x_of(*_options.loop_from), box.right()), right = LV_CLAMP(box.x, x_of(*_options.loop_to), box.right()), thick = tiny ? 1 : LV_MAX(2, t.px(5));
        const uint32_t color = bit ? 0xFFFFFF : readable(t.colors().success.color, behind(), 3);
        if (right > left) {
            p.rect({left, box.y - thick, right - left, thick}, 0, color);
        }
        for (const float end : {*_options.loop_from, *_options.loop_to}) {
            if (end >= _options.view && end <= _options.view + shown()) {
                p.rect({line_x(end), box.y, tiny ? 1 : LV_MAX(1, t.px(2)), box.h}, 0, color);
            }
        }
    }
    const uint32_t color = tone_color(t, _options.tone);
    const Box low = lane();
    if (low.h) {
        p.rect(low, 0, bit ? 0 : lightly_pressed(t, behind()));
        p.rect({low.x, low.bottom() - 1, low.w, 1}, 0, line);
    }
    for (const bool chosen : {false, true}) {           // Those that are selected are over the others
        for (int i = 0; i < count(); i++) {
            const RollNote &one = note(i);
            if (is_selected(one.id) != chosen) {
                continue;
            }
            const Box where = in_view(box_of(one));
            const bool taken = held() && stage()->focused_stop() == i;
            const uint32_t fill = bit ? 0xFFFFFF : readable(mix(behind(), color, 45 + one.velocity * 55 / 127), behind(), 2);
            if (low.h && one.at >= _options.view - 0.001f && one.at < _options.view + shown()) {
                const int x = x_of(one.at), high = LV_MAX(1, low.h * one.velocity / 127), wide = tiny ? 2 : LV_MAX(3, t.px(6));
                p.rect({x, low.bottom() - high, wide, high}, 0, bit ? 0xFFFFFF : taken || chosen ? ink : fill);
                if (!tiny) {
                    p.disc(x + wide / 2, low.bottom() - high, wide, bit ? 0xFFFFFF : taken || chosen ? ink : fill);
                }
            }
            if (!where.w) {
                continue;
            }
            if (bit) {
                p.rect(where.inset(-1), 0, 0);
            }
            if (one.length <= 0) {                      // It will be gone
                p.frame({where.x, where.y, LV_MAX(tiny ? 3 : t.px(8), where.w), where.h}, 0, bit ? 0xFFFFFF : readable(t.colors().danger.color, behind(), 3), 1);
                continue;
            }
            p.rect(where, tiny ? 0 : LV_MIN(t.px(3), where.h / 3), fill);
            if (chosen && bit) {
                p.rect(where.inset(1), 0, 0);
            } else if ((taken || chosen) && !tiny) {
                p.frame(where, LV_MIN(t.px(3), where.h / 3), ink, LV_MAX(1, t.px(2)));
            }
        }
    }
    if (_options.playhead && *_options.playhead >= _options.view && *_options.playhead <= _options.view + shown()) {
        const int x = line_x(*_options.playhead), thick = tiny ? 1 : LV_MAX(2, t.px(3));
        p.rect({x - thick / 2, box.y, thick, box.h}, 0, bit ? 0xFFFFFF : readable(t.colors().danger.color, behind(), 3));
    }
    if (_grip == Grip::Around) {
        p.dashes({LV_MIN(_around.x, _around.x + _around.w), LV_MIN(_around.y, _around.y + _around.h), LV_ABS(_around.w), LV_ABS(_around.h)}, bit ? 0xFFFFFF : readable(t.colors().focus, behind(), 3), tiny ? 1 : LV_MAX(1, t.px(2)));
    }
    if (_options.tools) {
        paint_tools(p);
    }
}

void PianoRoll::paint_tools(Painter &p) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    static const Icon *const signs[] = {&icons::several, &icons::split, &icons::trash, nullptr, nullptr};
    for (int i = 0; i < TOOLS; i++) {
        const Box box = tool_box(i);
        const bool can = i == Several || i > Remove || !_options.selected.empty(), on = i == Several && _several;
        Look look = control_look(t, on ? Variant::Solid : t.skin.one_bit() ? Variant::Outline : Variant::Soft, on ? Tone::Primary : Tone::Neutral, static_cast<uint8_t>(pressed_stop() == count() + 1 + i ? state() & PRESSED : 0), behind());
        look.deep = false;
        const Box face = p.box(box, stop_radius(count() + 1), look);
        const uint32_t ink = can ? look.ink : no_further(look.ink, t, look.filled ? look.fill : behind());
        if (signs[i]) {
            p.icon(*signs[i], face.cx(), face.cy(), tiny ? 9 : t.icon(Size::Small), ink);
            continue;
        }
        // How close it is. An arrow says in which direction
        const bool notes = i == CloserNotes;
        const int size = tiny ? 5 : t.px(10), x = face.x + (tiny ? 5 : t.px(20)), y = face.cy(), width = tiny ? 1 : LV_MAX(2, t.px(3));
        notes ? p.line(x, y - size, x, y + size, width, ink) : p.line(x - size, y, x + size, y, width, ink);
        for (const int side : {-1, 1}) {
            const int tip = side * size, back = tip - side * (tiny ? 2 : t.px(5)), beside = tiny ? 2 : t.px(5);
            for (const int other : {-1, 1}) {
                notes ? p.line(x, y + tip, x + other * beside, y + back, width, ink) : p.line(x + tip, y, x + back, y + other * beside, width, ink);
            }
        }
        const std::string says = word("times", {{"n", number_text(notes ? _options.zoom_notes : _options.zoom, closer().exact(notes ? _options.zoom_notes : _options.zoom))}});
        const int left = x + size + (tiny ? 1 : t.px(6));
        p.text(t.fonts.small, says, {left, face.y, face.right() - left - (tiny ? 0 : t.px(4)), face.h}, Align::Center, ink);
    }
}

// --- Fingers ------------------------------------------------------------------------------------------------------

bool PianoRoll::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grip = Grip::None;
        _grabbed.clear();
        _before = _options.notes;
        _view_then = _options.view, _low_then = _low;
        const Box low = lane();
        if (low.h && low.contains(touch.x, touch.y)) {  // The bar that is nearest, and of those the one that is selected
            int best = -1, away = 0;
            for (int i = 0; i < count(); i++) {
                const int far = LV_ABS(x_of(note(i).at) - touch.x) * 2 + (is_selected(note(i).id) ? 0 : 1);
                if (best < 0 || far < away) {
                    best = i, away = far;
                }
            }
            if (best >= 0 && away <= 2 * LV_MAX(4, theme().px(24)) + 1) {
                _grip = Grip::Velocity, _grabbed = note(best).id;
            }
            return false;
        }
        if (const int found = under(touch.x, touch.y); found >= 0) {
            const Box box = box_of(note(found));
            const int end = LV_MIN(theme().px(12), box.w / 3);
            _grabbed = note(found).id;
            _grip = touch.x >= box.right() - end ? Grip::End : touch.x < box.x + end ? Grip::Start : Grip::Body;
        } else if (_options.tools && plot().contains(touch.x, touch.y)) {
            _grip = _several ? Grip::Around : Grip::View;
            _around = {touch.x, touch.y, 0, 0};
        }
        return false;
    }
    if (touch.phase != Touch::Drag) {
        const Grip was = std::exchange(_grip, Grip::None);
        if (was == Grip::Around && touch.phase == Touch::Up) {
            std::vector<std::string> ids = _options.selected;
            const Box around = {LV_MIN(_around.x, _around.x + _around.w), LV_MIN(_around.y, _around.y + _around.h), LV_ABS(_around.w), LV_ABS(_around.h)};
            for (const RollNote &one : _options.notes) {
                const Box box = in_view(box_of(one));
                if (box.w && box.x < around.right() && box.right() > around.x && box.y < around.bottom() && box.bottom() > around.y && !is_selected(one.id)) {
                    ids.push_back(one.id);
                }
            }
            invalidate();
            pick(std::move(ids));
        } else if (was != Grip::None && was != Grip::Around && was != Grip::View && touch.phase == Touch::Up && held()) {
            stage()->let_go();
        } else {
            invalidate();
        }
        return false;
    }
    const Box box = plot();
    if (_grip == Grip::Around) {
        _around.w = LV_CLAMP(box.x, touch.x, box.right()) - _around.x, _around.h = LV_CLAMP(box.y, touch.y, box.bottom()) - _around.y;
        invalidate();
        return true;
    }
    if (_grip == Grip::View) {
        if (_options.zoom <= 1 && _options.zoom_notes <= 1) {
            return false;                               // All of it shows: this is for the page
        }
        finger_has(1);
        view_from(_options.zoom, _view_then - static_cast<float>(touch.dx) / static_cast<float>(LV_MAX(1, box.w)) * shown(), _options.zoom_notes, _low_then + to_whole(static_cast<float>(touch.dy) * static_cast<float>(rows()) / static_cast<float>(LV_MAX(1, box.h))));
        return true;
    }
    if (_grip == Grip::None || find(_grabbed) < 0 || !in(_before, _grabbed)) {
        return false;
    }
    if (_several) {
        _several = false;                               // Whoever drags one of them wants to move them
    }
    if (!held() || stage()->focused_stop() != find(_grabbed)) {
        const Ref<PianoRoll> self(this);
        if (!take_dial(find(_grabbed), true) || !self) {
            return true;
        }
        if (find(_grabbed) < 0) {                       // Another one that was let go of may have taken it away
            _grip = Grip::None;
            return true;
        }
        if (stage()->focused_stop() != find(_grabbed) && !take_dial(find(_grabbed), true)) {
            return true;
        }
        _part = _grip == Grip::Body ? 0 : _grip == Grip::Velocity ? 3 : 2;
    }
    const RollNote was = *in(_before, _grabbed);
    finger_has(0);
    const float by = units::rounded(static_cast<float>(touch.dx) / static_cast<float>(LV_MAX(1, box.w)) * shown(), _options.snap);
    Shift to;
    switch (_grip) {
    case Grip::Start: to.start = by; break;
    case Grip::End: to.length = by; break;
    case Grip::Velocity: to.velocity = to_whole(LV_CLAMP(1.0f, static_cast<float>(lane().bottom() - touch.y) / static_cast<float>(LV_MAX(1, lane().h)) * 127, 127.0f)) - was.velocity; break;
    default:
        to.at = by;
        to.note = -to_whole(static_cast<float>(touch.dy) * static_cast<float>(rows()) / static_cast<float>(LV_MAX(1, box.h)));
        break;
    }
    const std::vector<std::string> ids = with(_grabbed);
    if (ids.size() < 2 && _grip == Grip::Body) {
        RollNote one = was;
        one.at += to.at, one.note += to.note;
        put(find(_grabbed), std::move(one), true);
    } else {
        shift(ids, _before, to);
    }
    return true;
}

void PianoRoll::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    if (add_box().contains(x, y)) {
        if (take_dial(count())) {
            activate(count());
        }
        return;
    }
    for (int i = 0; _options.tools && i < TOOLS; i++) {
        if (tool_box(i).contains(x, y)) {
            const int stop = count() + 1 + i;
            if (i <= Remove) {
                take_dial(stop) ? activate(stop) : void();
            } else if (take_dial(stop, true)) {
                turned(x < tool_box(i).cx() ? -1 : 1);
            }
            return;
        }
    }
    const Box box = plot();
    const int on = under(x, y);
    if (on >= 0) {
        const std::string id = note(on).id;
        const Ref<PianoRoll> self(this);
        if (_several) {
            take_dial(on) ? activate(on) : void();
            return;
        }
        if (_options.tools && is_selected(id) && _options.selected.size() > 1) {        // Only this one from now on
            pick({id});
        }
        if (self && find(id) >= 0) {
            take_dial(find(id), true);
            invalidate();
        }
    } else if (box.contains(x, y)) {
        if (_several) {
            pick({});
            return;
        }
        const Ref<PianoRoll> self(this);
        if (held()) {                                   // What was held before is done
            stage()->let_go();
            if (!self || !stage()->usable(*this)) {
                return;
            }
        }
        RollNote one = next();
        one.at = std::floor(at_of(x) / _options.snap + 0.001f) * _options.snap;
        one.note = _low + rows() - 1 - (y - box.y) * rows() / LV_MAX(1, box.h);
        begin_edit();
        const std::string id = add(std::move(one));
        if (find(id) >= 0) {
            take_dial(find(id), true);
        }
        if (self) {
            tell();
        }
        if (self && !held()) {
            end_edit();
        }
    } else {
        stage()->tapped_beside();
    }
}

Ref<PianoRoll> piano_roll(lv_obj_t *parent, PianoRollOptions options)
{
    return make_with<PianoRoll>(parent, std::move(options));
}

} // namespace arx
