#pragma once

#include <set>
#include "cells.hpp"
#include "choose.hpp"
#include "music.hpp"
#include "parts.hpp"

// To play with, and what is played. A note that somebody plays goes straight to the app, and never through the registry: that is for what is so. None of these keeps time. The app says where a playhead is
namespace arx {

std::string note_text(int note, MiddleC middle, bool flats = false);        // "C#3", or what the app's words make of it: note_c_sharp and note_name

enum class KeyNames : uint8_t { None, C, All };

// What several that are about keys share. A key goes from one pixel to the next, as whole numbers, so that what is above keys lies exactly over them
Box key_box(const Theme &theme, const musical::Board &board, const Box &around, int note);
ControlPart octave_part(const std::string &label, int octave, int least, int most);
Box octave_box(const Theme &theme, const std::string &words, int width);        // Across from the label
void paint_octave(Painter &p, const Box &box, const std::string &words, bool can_less, bool can_more, bool held, uint32_t behind);

struct KeysOptions {
    std::string label{};
    std::string id{};                           // "keys" without a label
    int from = 48, to = 72;                     // The lowest and the highest, by their numbers in MIDI. An end that is black gets the white one beyond it
    int octave = 0;                             // By how many they are moved
    int least_octave = -3, most_octave = 3;     // The same twice: it can't be moved
    int velocity = 100;                         // Of a note, from 1 to 127
    bool by_place = false;                      // A finger further down on a key plays it louder. A dial always plays with `velocity`
    std::vector<int> held{};                    // Notes that sound, as the app says: played elsewhere, or by a sequencer
    std::vector<int> highlight{};               // From 0, which is C, to 11: those of a scale have a dot
    KeyNames names = KeyNames::C;               // Which have their name on them
    MiddleC middle_c = MiddleC::C3;             // What note 60 is called
    bool flats = false;                         // Db in place of C#
    int width = FILL;
    int height = 0;                             // Of the keys. 0: 170 pixels on a 466 pixel screen
    std::function<void(int note, int velocity, bool on)> on_note{};     // At once, when a key goes down and when it comes up. Then its velocity is 0. If the keys are deleted while one sounds its end comes in LVGL's next round
    std::function<void(int octave)> on_octave{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// The keys of a piano. A finger plays, and slides from one to the next. By dial the first place is the octave, which is held as every number, and then each key is one: it sounds as long as the dial is down. To others there is only the octave, <id>-octave
class Keys final : public Parted {
public:
    Keys(lv_obj_t *parent, KeysOptions options);
    void set_held(std::vector<int> notes);
    void set_highlight(std::vector<int> notes);
    int octave() const { return _options.octave; }
    void set_octave(int octave);                // Doesn't call back. A note that sounds goes on, and ends as the one that it was
    int sounding() const { return _note; }      // What a hand plays here, or -1
    int note_at(int key) const { return _options.from + key + 12 * _options.octave; }   // May be one that there isn't
    int keys() const { return _options.to - _options.from + 1; }
    int stops() const override { return places() + keys(); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;           // A short one, for a dial of which only one end of a press is heard
    bool held_down() const override { return stage()->focused_stop() >= places(); }
    void pushed(bool down) override;
    std::string reads() const override;
    std::function<void()> owes() override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override { return theme().metrics.tiny ? 0 : theme().px(stop < places() ? 12 : 4); }
    void part_changed(int part) override;
    std::string part_says(int part, float value) const override;

private:
    Box board() const;
    Box key_box(int key) const;
    int key_under(int x, int y) const;          // -1 beside them
    bool there_is(int key) const { return note_at(key) >= 0 && note_at(key) < musical::NOTES; }
    void strike(int key, int velocity);
    void lift();
    KeysOptions _options;
    musical::Board _board;
    int _key = -1, _note = -1;
};
Ref<Keys> keys(lv_obj_t *parent, KeysOptions options);

struct SequencerStep {
    std::string row{};                          // The id of its row. Empty with one row that has no name
    int step = 1;                               // From 1
    bool on = true;
    float amount = 1;                           // From 0 to 1
};

struct StepSequencerOptions {
    std::string label{};
    std::string id{};                           // "steps" without a label
    std::vector<Choice> rows{};                 // Left out: one without a name
    int steps = 16;                             // How many there are, at most 64
    int length = 0;                             // How many of them are played. 0: all
    int group = 4;                              // So many stand together
    std::vector<SequencerStep> on{};            // Those that are on, or keep an amount
    bool amounts = false;                       // Each has one, such as how loud it is. Then it is like a lit pad
    int playhead = 0;                           // The step that plays now, as the app says. 0: none
    Tone tone = Tone::Primary;
    int gap = -1;                               // Pixels between two steps. -1: 5 on a 466 pixel screen
    int row_gap = -1;                           // And from one row to the next. -1: as `gap`
    int width = FILL;
    std::function<void(const std::string &row, int step, bool on)> on_change{};
    std::function<void(const std::string &row, int step, float amount)> on_amount{};
    std::function<void(int length)> on_length{};        // Then a person can change that, too
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Steps of a pattern, one row for each sound. A press switches one. With amounts it is a lit pad: held down, turning changes how much, and one that is switched on without any gets all of it. What has no room beside each other goes on below. To others each is a toggle,
// <id>-<row>-<number>, a range with -amount if it has one, and how many are played <id>-length
class StepSequencer final : public Celled {
public:
    StepSequencer(lv_obj_t *parent, StepSequencerOptions options);
    std::vector<SequencerStep> on() const;
    void set_on(const std::vector<SequencerStep> &steps);       // All of them. Doesn't call back
    void set_playhead(int step);
    int length() const { return _options.length; }
    void set_length(int length);
    int stops() const override { return cells() + (_options.on_length ? 1 : 0); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    bool holds() const override;
    bool lets_go_by_itself() const override { return false; }
    bool held_down() const override { return _options.amounts && stage()->focused_stop() < cells(); }
    bool turns_while_down() const override { return _options.amounts; }
    void turned(int steps) override;
    bool together() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _endings.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    Result perform(const std::string &id, const Operation &operation) override;
    void tell_on(int index) override;
    void tell_amount(int index) override;
    void tell_held(int, bool) override {}
    int stop_radius(int stop) const override { return LV_MIN(Celled::stop_radius(stop), theme().px(8)); }       // Its bar has to have room

private:
    struct Way {                                // How it lies in its width
        int side, wide, high, line, block;      // Of the names; of a step; from row to row; how many steps are beside each other
    };
    int cells() const { return static_cast<int>(_cells.size()); }
    int gap() const { return _options.gap >= 0 ? _options.gap : theme().metrics.tiny ? 1 : theme().px(5); }
    int row_gap() const { return _options.row_gap >= 0 ? _options.row_gap : gap(); }
    const Choice &row(int index) const { return _options.rows[static_cast<size_t>(index / _options.steps)]; }
    std::string name(int index) const;
    std::string ending(int index) const;
    bool put_length(int length);
    Way way(int width) const;
    Box cell_box(int index, int width) const;
    StepSequencerOptions _options;
    std::string _endings;
};
Ref<StepSequencer> step_sequencer(lv_obj_t *parent, StepSequencerOptions options);

struct RollNote {
    std::string id{};                           // Left out: note-1 and so on
    int note = 60;
    float at = 0;                               // Quarters from the beginning
    float length = 1;
    int velocity = 100;                         // From 1 to 127. How strong its colour is
};

// What a person, or another program, did in one go: a drag of several notes is one. Those that were added are only in `after`, and those that are gone only in `before`. To undo it an app puts back what was before,
// by the ids
struct RollEdit {
    std::vector<std::string> ids{};             // Of all of them
    std::vector<RollNote> before{}, after{};
};

struct PianoRollOptions {
    std::string label{};
    std::string id{};                           // "roll" without a label
    std::vector<RollNote> notes{};
    int from = 48, to = 72;                     // The lowest and the highest that there can be
    float length = 8;                           // Quarters, of all of it
    int bar = 4;                                // Quarters in a bar
    float snap = 0.25f;                         // The division that notes begin and end on, in quarters: 0.25 for sixteenths, 0.3333333 for triplets of eighths
    std::vector<int> highlight{};               // From 0, which is C, to 11: the rows of a scale are lighter
    Maybe playhead{};                           // Quarters, as the app says
    Maybe loop_from{}, loop_to{};               // The same: what is played again and again
    float zoom = 1, view = 0;                   // How many times closer in time, up to 16, and where what shows begins, in quarters
    float zoom_notes = 1;                       // The same for how high notes are
    int view_notes = 0;                         // The lowest that shows. Below `from`: that
    std::vector<std::string> selected{};        // Ids of notes that are changed together
    bool velocities = false;                    // A lane below with a bar for each note: how hard it is played
    bool tools = false;                         // An editor for many notes: buttons to select several, to split, to remove and to come closer
    MiddleC middle_c = MiddleC::C3;
    bool flats = false;
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // Of the notes, without the lane and the buttons. 0: 230 pixels on a 466 pixel screen
    std::function<void(const std::vector<RollNote> &notes)> on_change{};        // A person changed them, also in the middle of a drag: all of them, from the first on. One that is shortened to nothing isn't among them
    std::function<void(const RollEdit &edit)> on_edit{};                        // The same once, when the hand lets go
    std::function<void(const std::vector<std::string> &ids)> on_select{};
    std::function<void(float zoom, float view, float zoom_notes, int view_notes)> on_view{};
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Notes over time. Each is a place for the dial, and the last one adds a note after the last, or after those that are selected, and holds it. A press takes a note: turning moves it, after the next press it changes its pitch, after the one after that its length, and with
// `velocities` then how hard it is. One that is shortened to nothing is gone when it is let go of, and not before. A finger drags a note, or either end of it for its length, and a tap beside all notes adds one. Those that are selected
// go together. A note is known by its id and never by its place.
//
// With `tools` there are buttons below: select several, after which a press or a tap selects a note or leaves it and a drag beside all notes selects what it goes around; split those that are selected; remove them; and how close it is in time
// and in pitch. A drag beside all notes moves what shows.
//
// To others it is a list of the notes, and the actions <id>-add ("C3 1 0.5 90": the note, the beat from 1, how long, how hard) and <id>-remove (ids). Without `tools` there are three ranges for each note, or four. With them there may be hundreds of notes, so there are
// <id>-split ("note-1 note-4 at 2.5") and <id>-change ("note-1 note-4: at +0.5, note -2, length 1, velocity 90") in place of those: all that it names, or nothing
class PianoRoll final : public Component {
public:
    PianoRoll(lv_obj_t *parent, PianoRollOptions options);
    const std::vector<RollNote> &notes() const { return _options.notes; }
    void set_notes(std::vector<RollNote> notes);        // Doesn't call back. The dial stays on its note, by the id
    void set_playhead(Maybe at);
    void set_loop(Maybe from, Maybe to);
    void set_snap(float snap);
    const std::vector<std::string> &selected() const { return _options.selected; }
    void select(std::vector<std::string> ids);          // Those that there are. Doesn't call back
    void set_view(float zoom, float view, float zoom_notes, int view_notes);    // Doesn't call back
    float zoom() const { return _options.zoom; }
    float view() const { return _options.view; }
    float zoom_notes() const { return _options.zoom_notes; }
    int view_notes() const { return _low; }
    // As a person does it, so all of these call back: on_edit once for each. False, and nothing done, if one of these ids isn't there
    bool split(const std::vector<std::string> &ids, Maybe at = {});             // There, or each in its middle. What is too short stays whole
    bool remove_notes(const std::vector<std::string> &ids);
    int stops() const override { return count() + 1 + (_options.tools ? TOOLS : 0); }
    Box stop_box(int stop) const override;
    bool holds() const override;
    bool lets_go_by_itself() const override { return false; }
    void taken() override;
    void activate(int stop) override;
    void turned(int steps) override;
    bool next_part() override;
    void let_go() override;
    void stop_reached(int stop) override;
    bool together() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _endings.c_str(); }
    Box note_box(const std::string &id) const;          // Where it is drawn, as far as it is in view. Without width if it isn't

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override { return theme().metrics.tiny ? 0 : theme().px(stop > count() ? 10 : 4); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    enum Tool { Several, Split, Remove, Closer, CloserNotes, TOOLS };
    enum class Grip : uint8_t { None, Body, Start, End, Velocity, Around, View };
    struct Shift {                              // What is done to a note, or to several at once
        float at = 0, start = 0, length = 0;    // `start` moves the beginning alone
        int note = 0, velocity = 0;
    };
    int count() const { return static_cast<int>(_options.notes.size()); }
    RollNote &note(int index) { return _options.notes[static_cast<size_t>(index)]; }
    const RollNote &note(int index) const { return _options.notes[static_cast<size_t>(index)]; }
    int find(const std::string &id) const;      // -1 if there is none
    bool is_selected(const std::string &id) const;
    void name_them();
    void put_notes(std::vector<RollNote> notes);
    RollNote fit(RollNote one, bool may_be_nothing) const;
    RollNote stays(RollNote one, const RollNote &was) const;    // One that only got longer begins where it did, and ends at the end of the roll at the latest
    bool put(int index, RollNote to, bool may_be_nothing);      // From a person: calls back if it is another one
    bool shift(const std::vector<std::string> &ids, const std::vector<RollNote> &from, const Shift &by);        // The same for several, from how they were
    std::vector<std::string> with(const std::string &id) const; // It, and those that are selected with it
    void pick(std::vector<std::string> ids);    // From a person
    std::string add(RollNote one);              // Its id. Doesn't call back
    void sort();                                // From the first on. The dial stays on its note
    void begin_edit();
    void end_edit();                            // Calls back if anything is another one
    void tell();
    RollNote next() const;                      // What is added where nobody says which
    bool change(const std::string &how, Result &gives);
    void fit_view();
    void show_note(int index);                  // Brings it into view
    void look_at(float zoom, float view, float zoom_notes, int low);
    void view_from(float zoom, float view, float zoom_notes, int low);          // From a person
    float shown() const { return _options.length / _options.zoom; }             // Quarters
    int rows() const;
    Box plot() const;
    Box lane() const;
    Box tool_box(int tool) const;
    int x_of(float at) const;
    float at_of(int x) const;
    Box box_of(const RollNote &one) const;      // May lie beyond the plot
    Box in_view(Box box) const;
    Box add_box() const;
    int under(int x, int y) const;
    std::string words(const RollNote &one) const;       // "C3, beat 1, 0.5 long"
    void paint_tools(Painter &p) const;
    PianoRollOptions _options;
    std::string _endings;
    int _part = 0, _count = 0;                  // 0 where, 1 how high, 2 how long, 3 how hard
    std::vector<std::string> there(const std::vector<std::string> &ids) const;
    std::vector<std::string> _selected;         // As they were said last, by the app or by a person, also those that aren't there now
    float _length = 0;                          // As it was said. It is no shorter than a step
    int _low = 0;                               // The lowest that shows
    bool _several = false, _editing = false;
    std::vector<RollNote> _start;               // As they were when this edit began
    Grip _grip = Grip::None;
    std::string _grabbed;                       // The id of what a finger has
    std::vector<RollNote> _before;              // All of them, as they were when it came down
    float _view_then = 0;
    int _low_then = 0;
    Box _around{};
};
Ref<PianoRoll> piano_roll(lv_obj_t *parent, PianoRollOptions options);

enum class ClipState : uint8_t { Empty, Stopped, Queued, Playing, Recording };

struct Clip {
    std::string track{}, scene{};               // Their ids
    std::string name{};
    ClipState state = ClipState::Stopped;
    std::optional<uint32_t> color{};            // 0xRRGGBB, in place of the tone
};

struct ClipGridOptions {
    std::string label{};
    std::string id{};                           // "clips" without a label
    std::vector<Choice> tracks{};               // The columns
    std::vector<Choice> scenes{};               // The rows
    std::vector<Clip> clips{};                  // What isn't named is empty
    bool can_record = false;                    // An empty place can be pressed, too
    Tone tone = Tone::Primary;
    int width = FILL;
    std::function<void(const std::string &track, const std::string &scene, bool on)> on_clip{};      // It is to play, or to stop. What becomes of it the app says, as that takes until the next bar
    std::function<void(const std::string &scene)> on_scene{};   // All of a row. Without it there are no buttons for that
    std::function<void(const std::string &track)> on_stop{};    // All of a column
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Clips by track and scene, as a set to be played live has them. A press asks for one to play, or for one that plays or waits to stop, and what shows is only what the app says. Each state has an icon besides its colour. To others a clip is a toggle, <id>-<track>-<scene>, that is on while it
// plays, records or waits for that, and a scene an action, <id>-scene-<scene>
class ClipGrid final : public Component {
public:
    ClipGrid(lv_obj_t *parent, ClipGridOptions options);
    const std::vector<Clip> &clips() const { return _options.clips; }
    void set_clips(std::vector<Clip> clips);
    bool set_state(const std::string &track, const std::string &scene, ClipState state);        // False if there is no such place
    void set_names(std::vector<Choice> tracks, std::vector<Choice> scenes);     // Each stays what it is, by its ids
    int stops() const override { return static_cast<int>(_places.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    bool together() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _endings.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override { return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(12)); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    struct Place {
        int track, scene;                       // -1: the button of all of them
        std::string ending;
    };
    void place_them();
    const Clip *at(const Place &place) const;
    ClipState state_at(const Place &place) const;
    bool usable(const Place &place) const { return place.track < 0 || place.scene < 0 || _options.can_record || state_at(place) != ClipState::Empty; }
    std::string name(const Place &place) const;
    ClipGridOptions _options;
    std::vector<Place> _places;
    std::string _endings;
};
Ref<ClipGrid> clip_grid(lv_obj_t *parent, ClipGridOptions options);

struct ScaleChooserOptions {
    std::string label{};
    std::string id{};                           // "scale" without a label
    int root = 0;                               // From 0, which is C, to 11
    std::string mode = "major";                 // The id of one of musical::modes()
    std::vector<std::string> modes{};           // Those to choose from. Left out: all of them
    bool flats = false;
    int rows = 3;                               // Of its wheels
    int width = FILL;
    std::function<void(int root, const std::string &mode)> on_change{};
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A root and a mode on two wheels, and below them which notes that has: notes() is what `highlight` of keys and a roll takes. To others it is an action, <id>, that takes both at once, such as "C# minor", and two lists, <id>-root and <id>-mode
class ScaleChooser final : public Component {
public:
    ScaleChooser(lv_obj_t *parent, ScaleChooserOptions options);
    int root() const { return _options.root; }
    const std::string &mode() const { return _options.mode; }
    bool set(int root, const std::string &mode);        // False, and nothing changed, if it isn't one to choose. Doesn't call back
    std::vector<int> notes() const;             // From 0 to 11
    std::string value() const;                  // "C# minor", the same in every language
    bool together() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return "-root -mode"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void restyled() override;
    void enabled_changed() override;
    int reach() const override { return 0; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void put(int root, const std::string &mode);
    int mode_at() const;
    ScaleChooserOptions _options;
    Ref<Wheel> _root, _mode;
    bool _showing = false;
};
Ref<ScaleChooser> scale_chooser(lv_obj_t *parent, ScaleChooserOptions options);
void paint_scale(Painter &p, Box box, const std::vector<int> &notes, int root, uint32_t behind);        // One octave

} // namespace arx
