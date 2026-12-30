#pragma once

#include "field.hpp"
#include "music.hpp"
#include "showing.hpp"

// Notes to enter, and messages to look at
namespace arx {

struct NoteFieldOptions {
    std::string label{};
    std::string id{};                           // "note" without a label
    FieldNumber value = 60;                     // The number of the note, from 0 to 127. It can be none, or nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    int min = 0, max = 127;
    MiddleC middle_c = MiddleC::C3;             // What note 60 is called: makers differ
    bool flats = false;                         // Db in place of C#
    int width = FILL;
    std::function<void(FieldNumber note, bool valid)> on_change{};
    bool required = false;
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A note by its name and its octave. C#3 and 61 are the same value, and both can be typed and pasted. Across from its label is the number
class NoteField final : public Field {
public:
    NoteField(lv_obj_t *parent, NoteFieldOptions options);
    FieldNumber value() const { return !known() ? FieldNumber() : is_empty() ? FieldNumber::none() : FieldNumber(_note); }
    std::string text() const { return has_value() ? musical::name_of(_note, _options.middle_c, _options.flats) : std::string(); }       // The same in every language
    bool set_value(FieldNumber note);                   // False if it isn't one from min to max. Doesn't call back
    void hold_value(const std::string &text) override;
    Reason why_not(const std::string &text) const override;
    using Field::why_not;
    int parts() const override { return 2; }
    const char *id_endings() const override { return "-pitch -octave"; }

protected:
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    bool take(const std::string &text) override;
    std::string said() const override { return text(); }
    std::string note() const override;
    bool has_note() const override { return true; }
    Typed enter_part(int part, const std::string &run) override;
    void empty_part(int part) override;
    bool number_of(int part, Affordance &to) const override;
    std::string part_name(int part, const std::string &) const override;

private:
    Reason why_it_wont() const override { return problem(_note); }
    void begin_again() override { _note = 60; }
    Reason problem(int note) const;
    void put(int note);                         // From a person
    NoteFieldOptions _options;
    int _note = 60;
};
Ref<NoteField> note_field(lv_obj_t *parent, NoteFieldOptions options);

enum class MidiKind : uint8_t { NoteOn, NoteOff, PolyPressure, Control, Program, Pressure, Bend, Clock, Start, Continue, Stop, Sysex, Other };

struct MidiEvent {
    MidiKind kind = MidiKind::Other;
    int channel = 0;                            // From 1 to 16. 0: it is for all of them
    int number = 0;                             // The note, the controller, or the program from 0
    int value = 0;                              // Velocity, pressure, value, or a bend from -8192 to 8191. Of a sysex how many bytes it has
    std::string at{};                           // When it came, in the app's words
    std::string port{};                         // Where from, in the app's words
};
std::string midi_text(const MidiEvent &event, MiddleC middle = MiddleC::C3);    // "Note on C#3, velocity 100, channel 1"

struct MidiMonitorOptions {
    std::string label{};
    std::string id{};                           // "log" without a label
    std::vector<MidiEvent> events{};            // What is there already, the oldest first
    MiddleC middle_c = MiddleC::C3;
    int rows = 6;
    int most = 500;
    int width = FILL;
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// What came in, line by line: a log_view that is handed messages and not words
class MidiMonitor final : public LogView {
public:
    MidiMonitor(lv_obj_t *parent, MidiMonitorOptions options);
    void add(const MidiEvent &event) { LogView::add(midi_text(event, _middle_c)); }

private:
    MiddleC _middle_c;
};
Ref<MidiMonitor> midi_monitor(lv_obj_t *parent, MidiMonitorOptions options);

} // namespace arx
