#pragma once

#include "choose.hpp"
#include "fingers.hpp"
#include "music.hpp"
#include "parts.hpp"
#include "playing.hpp"

// Surfaces to play and to shape sound with: notes that fall on keys, keys that bend, a puck that moves two things, and one that knows how hard it is pressed. A note or a touch is an event, and goes straight to the
// app. None of these keeps time
namespace arx {

// --- Notes that fall on keys --------------------------------------------------------------------------------------

enum class LaneHand : uint8_t { None, Left, Right };
enum class LaneState : uint8_t {
    Waiting,
    Due,            // It is to be played now
    Hit,            // It was, and in time
    Missed,
};

struct LaneNote {
    std::string id{};                           // Left out: note-1 and so on
    int note = 60;
    float at = 0;                               // When it begins, and how long it is. In quarters, or whatever `time` is in
    float length = 1;
    LaneHand hand = LaneHand::None;             // Which is to play it: a letter, and another colour
    LaneState state = LaneState::Waiting;       // As the app says
    std::optional<uint32_t> color{};            // 0xRRGGBB, in place of the tone
};

struct NoteLanesOptions {
    std::string label{};
    std::vector<LaneNote> notes{};
    int from = 48, to = 72;                     // As those of the keys below it, and so is the octave: an app has one range and hands it to both. With the same width each lane is over its key
    int octave = 0;
    float time = 0;                             // Now, as the app says. What is played now is at the lower edge
    float shows = 4;                            // How much time is above that
    int bar = 4;                                // A line for each so many. 0: none
    MiddleC middle_c = MiddleC::C3;
    bool flats = false;
    Tone tone = Tone::Primary;
    Tone left_tone = Tone::Success;             // Of those for the left hand
    int width = FILL;
    int height = 0;                             // 0: 230 pixels on a 466 pixel screen
};

// Notes that come down, a lane for each key, as those who learn a piece see it. Only to look at. Nothing moves unless the app hands in another time, and it says itself which are due and which were hit
class NoteLanes final : public Component {
public:
    NoteLanes(lv_obj_t *parent, NoteLanesOptions options);
    const std::vector<LaneNote> &notes() const { return _options.notes; }
    void set_notes(std::vector<LaneNote> notes);
    void set_time(float time);
    bool set_state(const std::string &id, LaneState state);     // False if there is none with this id
    void set_octave(int octave);
    std::string reads() const override;         // "Piece: now C3, E3, then G3 in 1.5"
    Box note_box(size_t index) const;           // Where it is, as far as it is in view. Without height if it isn't

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    void name_them();
    Box plot() const;
    int y_of(float at) const;
    std::string name(const LaneNote &one) const;
    NoteLanesOptions _options;
    musical::Board _board;
};
Ref<NoteLanes> note_lanes(lv_obj_t *parent, NoteLanesOptions options);

// --- Keys that bend -----------------------------------------------------------------------------------------------

// A note that a finger plays, with all that it says. musical::mpe makes of it what can be sent
struct MpeNote {
    int finger = 0;                             // As the platform calls it, until it is gone
    int note = 60;                              // The one that it began as, and it stays that
    int channel = 0;                            // Of the zone's members, from 1. 0: it has none
    int velocity = 100;                         // From 1 to 127
    float bend = 0;                             // Semitones from the note, by how far it slid to the side
    float slide = 0;                            // Up and down the key, from 0 to 1
    Maybe pressure{};                           // From 0 to 1. Nothing: the hardware doesn't say
    int lift = 64;                              // At its end: how fast the finger went up, from 0 to 127. 64 where nobody measures that
};

struct MpeKeysOptions {
    std::string label{};
    std::string id{};                           // "keys" without a label
    int from = 48, to = 72;                     // As those of keys
    int octave = 0;
    int least_octave = -3, most_octave = 3;
    int bend_range = 48;                        // musical::mpe::BEND. Semitones, at most 96. The receiver has to have the same: mpe::bend_range()
    bool relative_slide = false;                // Where a finger comes down is the middle of its slide, wherever on the key that is
    int members = 15;                           // How many channels the notes have, from 1 to 15
    bool upper = false;                         // They are those of the upper zone, below channel 16
    int velocity = 100;                         // For who doesn't measure it, and for the dial
    std::vector<int> held{};                    // Notes that sound, as the app says
    std::vector<int> highlight{};               // From 0, which is C, to 11: those of a scale have a dot
    KeyNames names = KeyNames::C;
    MiddleC middle_c = MiddleC::C3;
    bool flats = false;
    int width = FILL;
    int height = 0;                             // Of the surface. 0: 200 pixels on a 466 pixel screen
    std::function<void(const MpeNote &note)> on_start{};
    std::function<void(const MpeNote &note)> on_move{};         // Its bend, its slide or its pressure is another one
    std::function<void(const MpeNote &note)> on_end{};          // Once for each that began, also if the keys are disabled, covered or deleted meanwhile. Then in LVGL's next round
    std::function<void(int octave)> on_octave{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One surface without gaps, on which each finger is a note of its own: to the side it bends, up and down the key it slides, and it has its pressure and how fast it came and went. LVGL has one finger and no pressure, so
// here a platform that has more hands them in. By dial it is as keys are, and turning while a key is down bends it, by a tenth of a semitone. To others there is only the octave
class MpeKeys final : public Parted {
public:
    static constexpr float DIALED = 0.1f;
    MpeKeys(lv_obj_t *parent, MpeKeysOptions options);
    void finger_down(const Finger &finger);
    void finger_move(const Finger &finger);
    void finger_up(int finger, Maybe speed = {});
    std::vector<MpeNote> sounding() const;      // What fingers play, the first that came first
    void set_held(std::vector<int> notes);
    void set_highlight(std::vector<int> notes);
    int octave() const { return _options.octave; }
    void set_octave(int octave);                // Doesn't call back. What sounds goes on
    const musical::Board &board() const { return _board; }
    int stops() const override { return places() + _board.keys(); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    bool held_down() const override { return stage()->focused_stop() >= places(); }
    bool turns_while_down() const override { return at(DIAL_FINGER) >= 0; }
    void pushed(bool down) override;
    void turned(int steps) override;
    void covered() override { end_all(); }
    std::function<void()> owes() override;
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override { return theme().metrics.tiny ? 0 : theme().px(stop < places() ? 12 : 4); }
    void part_changed(int part) override;
    std::string part_says(int part, float value) const override;

private:
    struct Down {
        MpeNote is;
        int key;                                // On the board, whatever the octave was
        float x, up, now_x, now_up;             // Where it began, and where it is
    };
    int at(int finger) const;                   // -1 if it isn't down
    bool there_is(int key) const { return note_of(key) >= 0 && note_of(key) < musical::NOTES; }
    int note_of(int key) const { return key + 12 * _options.octave; }
    void end(int index, Maybe speed);
    void end_all();
    Box surface() const;
    MpeKeysOptions _options;
    musical::Board _board;
    musical::mpe::Channels _channels;
    std::vector<Down> _down;
};
Ref<MpeKeys> mpe_keys(lv_obj_t *parent, MpeKeysOptions options);

// --- A puck that moves two things ---------------------------------------------------------------------------------

// Something that an axis can be for, with its value
struct XyTarget {
    std::string id{};                           // Made from the label if left out
    std::string label{};
    float value = 0, min = 0, max = 100, step = 1;
    std::string unit{};
    std::vector<Mark> marks{};
    ValueScale scale{};
    int steps = 0;
    Maybe default_value{};
    Says says{};                                // The app's own words for it, on whichever axis it is: {{0.445, "1.2 kHz"}}, or a function. With them no number is written for it, also where there are none for the value that it has now
};

struct XyFieldOptions {
    std::string label{};
    std::string id{};                           // "xy" without a label
    std::vector<XyTarget> targets{};            // What there is to choose from, each with its value
    std::string x{}, y{};                       // The ids of those that the two axes are for. Left out: the first and the second
    bool can_choose = true;                     // Two choosers below it. Off: the app alone says it
    bool sprung = false;                        // Both go back to their defaults, or else to 0 or the lowest value, when a hand lets go
    int size = 0;                               // How high the field is, and how wide at most. 0: 240 pixels on a 466 pixel screen
    Tone tone = Tone::Primary;
    int width = FILL;
    std::function<void(const std::string &target, float value)> on_change{};        // Once for each axis that moved
    std::function<void(const std::string &x, const std::string &y)> on_choose{};    // The axes are for others now
    std::vector<DisabledPart> disabled_parts{};     // By the ids of targets: "cutoff"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A field with a puck, and below it what x and what y are for. The value is the truth: with another thing on an axis the puck goes to where that one is, and nothing is changed by it. Choosing for one axis what the other has
// swaps them, so no thing is on both. By dial a press holds x, the next one y, and one more lets go. To others: <id>-x and <id>-y, ranges with the scale, the marks and the default of what they are for, and an action for each
// chooser, <id>-x-target and <id>-y-target
class XyField final : public Parted {
public:
    XyField(lv_obj_t *parent, XyFieldOptions options);
    const std::string &x() const { return _options.x; }
    const std::string &y() const { return _options.y; }
    bool choose(const std::string &x, const std::string &y);    // False, and nothing changed, if there is none of them or they are the same. Doesn't call back
    bool set(const std::string &target, float value);           // Whether an axis is for it or not. False if there is none. Doesn't call back
    Maybe value(const std::string &target) const;
    bool set_says(const std::string &target, Says says);        // Other words for it. False if there is none
    void set_targets(std::vector<XyTarget> targets) { set_targets(std::move(targets), std::string(_options.x), std::string(_options.y)); }        // An axis whose thing is gone is for the first one that is free
    void set_targets(std::vector<XyTarget> targets, const std::string &x, const std::string &y);        // With what each axis is for, as it is made: empty is the first that is free
    void nudge(int x, int y);                   // By a person at two dials. The focus stays where it is
    void let_go() override;
    Box stop_box(int stop) const override;
    std::optional<PartMark> part_mark(const std::string &part) const override;
    std::string reads() const override;
    lv_point_t puck() const;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void restyled() override;
    void enabled_changed() override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_MIN(theme().card_radius(), theme().px(20)); }
    void part_changed(int part) override;

private:
    XyTarget *find_target(const std::string &id);
    std::string name_of_target(const XyTarget &one) const { return heard_name(one.id, one.label.empty() ? one.id : one.label); }
    std::vector<Choice> choices() const;
    void parts_renamed() override;
    const XyTarget *find_target(const std::string &id) const;
    std::string &axis(bool second) { return second ? _options.y : _options.x; }
    const std::string &axis(bool second) const { return second ? _options.y : _options.x; }
    void settle_axes();                         // Each is for something that there is, and not both for the same
    void build();
    void show_choosers();
    void picked(bool second, int index);
    void go_to(int x, int y);
    std::string aside() const;
    float rest(int part) const;
    Box field() const;
    Box inner() const;
    int choosers_height() const;
    XyFieldOptions _options;
    Ref<Select> _choosers[2];
    bool _dragged = false;
};
Ref<XyField> xy_field(lv_obj_t *parent, XyFieldOptions options);

// --- A surface that knows how hard it is pressed ------------------------------------------------------------------

enum class SurfaceMode : uint8_t {
    Pads,           // Rows and columns of them, which light
    Faders,         // Beside each other
    Drums,          // Eight places, as large as they matter: drum_pads()
    Free,           // Nothing but the surface
};

struct SurfacePad {
    std::string id{};                           // Made from the label, or pad-1 and so on
    std::string label{};
    bool lit = false;                           // As the app says. Pressing one changes nothing about it
    std::optional<uint32_t> color{};            // 0xRRGGBB, in place of the tone
    int note = -1;                              // What it plays, for the app: a touch says it again. Its name is written if there is no label
};

struct SurfaceFader {
    std::string id{};                           // Made from the label, or fader-1 and so on
    std::string label{};
    float value = 0;                            // From 0 to 1
    std::optional<uint32_t> color{};
};

struct SurfaceTouch {
    int finger = 0;
    std::string on{};                           // The id of the pad or the fader that it came down on, and it stays that. Empty: none
    int note = -1;                              // Of that pad
    float x = 0, y = 0;                         // Now: from 0 to 1, to the right and up. On a pad it is where on that, and else where on the surface
    Maybe pressure{};                           // From 0 to 1. Nothing: the hardware doesn't say
    Maybe speed{};                              // At its beginning how hard it came down, and at its end how fast it went up. Nothing: nobody measured it
};

struct XyzSurfaceOptions {
    std::string label{};
    std::string id{};                           // "surface" without a label
    SurfaceMode mode = SurfaceMode::Pads;
    std::vector<SurfaceMode> modes{};           // Those that others may choose from. Left out: only the one that it is in
    std::vector<SurfacePad> pads{};             // Row by row, from the top. With Drums those that differ from drum_pads(), by their ids. Left out: as many as there are places, without names
    int columns = 4, rows = 4;                  // Of the pads
    std::vector<SurfaceFader> faders{};         // Left out: four
    MiddleC middle_c = MiddleC::C3;
    bool flats = false;
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // 0: 300 pixels on a 466 pixel screen
    std::function<void(const SurfaceTouch &touch)> on_start{};
    std::function<void(const SurfaceTouch &touch)> on_move{};
    std::function<void(const SurfaceTouch &touch)> on_end{};    // Once for each that began, whatever happens meanwhile
    std::function<void(const std::string &fader, float value)> on_fader{};
    std::function<void(SurfaceMode mode)> on_mode{};            // Another program chose it
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// What is drawn on it goes by its mode, and under each finger there is a mark that is larger and stronger the harder it is pressed. Where the hardware doesn't say how hard, it is a ring of one size. Touches are events for the
// app. To others: the mode, a choice, <id>-mode; with pads a list, <id>, of which ones are lit; with faders a range for each, <id>-<fader>. No one of these plays anything. The dial goes from pad to pad, and each is touched as long
// as it is down; faders are held and turned. A free surface has no place for a dial
class XyzSurface final : public Component {
public:
    XyzSurface(lv_obj_t *parent, XyzSurfaceOptions options);
    void finger_down(const Finger &finger);
    void finger_move(const Finger &finger);
    void finger_up(int finger, Maybe speed = {});
    std::vector<SurfaceTouch> touches() const;  // The first that came first
    SurfaceMode mode() const { return _options.mode; }
    void set_mode(SurfaceMode mode);            // Every touch ends. Doesn't call on_mode
    const std::vector<SurfacePad> &pads() const { return _pads; }
    void set_pads(std::vector<SurfacePad> pads);
    bool light(const std::string &pad, bool lit);               // False if there is none
    bool set_fader(const std::string &fader, float value);      // The same. Doesn't call back
    Maybe fader(const std::string &fader) const;
    int stops() const override;
    Box stop_box(int stop) const override;
    bool holds() const override { return _options.mode == SurfaceMode::Faders; }
    bool lets_go_by_itself() const override { return false; }
    bool held_down() const override { return has_pads(); }
    void pushed(bool down) override;
    void activate(int stop) override;
    void turned(int steps) override;
    void covered() override { end_all(); }
    std::function<void()> owes() override;
    bool together() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _endings.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override { return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(14)); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    struct Down {
        SurfaceTouch is;
        int place;                              // Of the pad or the fader, or -1
        float x, y;                             // On the surface
    };
    bool has_pads() const { return _options.mode == SurfaceMode::Pads || _options.mode == SurfaceMode::Drums; }
    void fill_in();
    int at(int finger) const;
    int place_under(float x, float y) const;
    void say_place(Down &one) const;
    void follow(const Down &one);               // A fader goes where its finger is
    bool put(int fader, float value);
    void end(int index, Maybe speed);
    void end_all();
    Box surface() const;
    std::string name(int pad) const;
    void offer_mode();
    XyzSurfaceOptions _options;
    std::vector<SurfaceMode> _modes;            // That the app offers. `_options.modes` has the one that it is in as well
    std::vector<SurfacePad> _pads;
    std::string _endings;
    std::vector<Down> _down;
};
Ref<XyzSurface> xyz_surface(lv_obj_t *parent, XyzSurfaceOptions options);

struct DrumPlace {                              // In shares of the surface, from its top left corner
    const char *id;                             // Also of its word
    int note;                                   // As General MIDI has it on channel 10
    float x, y, w, h;
};
Constants<DrumPlace> drum_pads();

} // namespace arx
