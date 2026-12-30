#include "../midi.hpp"
#include "../playing.hpp"

#include <algorithm>

namespace arx {

// --- NoteField ----------------------------------------------------------------------------------------------------

NoteField::NoteField(lv_obj_t *parent, NoteFieldOptions options) : Field(parent, options.id, options.label, "note", options.width), _options(std::move(options))
{
    _options.min = LV_CLAMP(0, _options.min, musical::NOTES - 1);
    _options.max = LV_CLAMP(_options.min, _options.max, musical::NOTES - 1);
    hold_value(_options.value.text());
    begins(_options.value.known(), _options.value.is_empty());
}

Reason NoteField::problem(int note) const
{
    return note < _options.min ? because("too_low") : note > _options.max ? because("too_high") : Reason{};
}

Reason NoteField::why_not(const std::string &text) const
{
    const std::optional<int> note = musical::parse_note(text, _options.middle_c);
    return text.empty() ? no_value() : note ? problem(*note) : because("not_a_note");
}

void NoteField::hold_value(const std::string &text)
{
    if (text.empty()) {
        clear();
    } else if (const std::optional<int> note = musical::parse_note(text, _options.middle_c)) {
        _note = *note;
        has_one();
        invalidate();
        changed();
    }
}

bool NoteField::set_value(FieldNumber note)
{
    if (!note.is_number()) {
        return note.known() ? says_none({}) : (set_unknown(), true);
    }
    if (note < 0 || note >= musical::NOTES || problem(note)) {
        return false;
    }
    hold_value(note.text());
    return true;
}

void NoteField::put(int note)
{
    if (note != _note || !has_value()) {
        _note = note;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value(), is_valid());
    }
}

bool NoteField::take(const std::string &text)
{
    if (why_not(text)) {
        return false;
    }
    if (text.empty()) {
        const bool other = !known() || !is_empty();
        has_none();
        if (other) {
            call(_options.on_change, value(), true);
        }
        return true;
    }
    put(*musical::parse_note(text, _options.middle_c));
    return true;
}

std::string NoteField::note() const
{
    return has_value() ? word("note_number", {{"n", std::to_string(_note)}}) : std::string();
}

// Through the twelve of this octave, or through the octaves, and around at the end. What isn't from min to max is passed over
void NoteField::change(int part, int steps, int)
{
    std::vector<int> all;
    for (int note = _options.min; note <= _options.max; note++) {
        if (part == 0 ? note / 12 == _note / 12 : note % 12 == _note % 12) {
            all.push_back(note);
        }
    }
    if (all.empty()) {                                  // The app holds one that is far from all of these
        put(LV_CLAMP(_options.min, _note, _options.max));
        return;
    }
    const auto at = std::find(all.begin(), all.end(), _note);
    put(all[static_cast<size_t>(at == all.end() ? 0 : turned_by(static_cast<int>(at - all.begin()), steps, static_cast<int>(all.size())))]);
}

std::vector<Field::Piece> NoteField::pieces(bool) const
{
    std::vector<Piece> all(2);
    std::string name = note_text(_note, _options.middle_c, _options.flats);
    const std::string octave = std::to_string(musical::octave_of(_note, _options.middle_c));
    const size_t at = name.rfind(octave);
    all[0].text = at == std::string::npos ? name : name.substr(0, at);
    all[0].first = 0, all[0].count = 1, all[0].digits = 2;
    all[1].text = octave;
    all[1].first = 1, all[1].count = 1, all[1].digits = 1;
    if (!has_value()) {
        all[0].text = all[1].text = "-";
    }
    return all;
}

// A letter, and then a sharp or a flat, or a digit, which is for the octave
Field::Typed NoteField::enter_part(int part, const std::string &run)
{
    const int octave = musical::octave_of(_note, _options.middle_c);
    if (part == 0) {
        const std::optional<int> in = run.size() > 3 || run.find_first_of("0123456789-") != std::string::npos ? std::nullopt : musical::parse_note(run + "4", MiddleC::C4);
        if (!in) {
            return Typed::Refused;
        }
        const int to = musical::note_of(((*in - 60) % 12 + 12) % 12, octave, _options.middle_c);
        if (to < 0 || to >= musical::NOTES) {
            return Typed::Refused;
        }
        put(to);
        return run.size() > 1 ? Typed::Full : Typed::More;
    }
    if (run == "-") {
        return Typed::More;
    }
    const std::optional<int> to = musical::parse_note("C" + run, _options.middle_c);
    if (!to || *to + _note % 12 >= musical::NOTES) {
        return Typed::Refused;
    }
    put(*to + _note % 12);
    return Typed::Full;
}

void NoteField::empty_part(int part)
{
    const int octave = part ? 0 : musical::octave_of(_note, _options.middle_c), in = part ? _note % 12 : 0;
    put(LV_CLAMP(0, musical::note_of(in, octave, _options.middle_c), musical::NOTES - 1));
}

// Both go through what they can be with the other one as it is
bool NoteField::number_of(int part, Affordance &to) const
{
    const int octave = musical::octave_of(_note, _options.middle_c), in = _note % 12;
    int low = 1000, high = -1000;
    for (int note = _options.min; note <= _options.max; note++) {
        if (part == 0 ? note / 12 == _note / 12 : note % 12 == in) {
            const int is = part == 0 ? note % 12 : musical::octave_of(note, _options.middle_c);
            low = LV_MIN(low, is), high = LV_MAX(high, is);
        }
    }
    const int is = part == 0 ? in : octave;
    to.value = static_cast<float>(is), to.min = static_cast<float>(LV_MIN(low, is)), to.max = static_cast<float>(LV_MAX(high, is));
    to.unit = part == 0 ? "-pitch" : "-octave";
    if (part == 0) {
        std::string name = note_text(_note, _options.middle_c, _options.flats);
        const size_t at = name.rfind(std::to_string(octave));
        to.says = at == std::string::npos ? name : name.substr(0, at);
    }
    return true;
}

std::string NoteField::part_name(int part, const std::string &) const
{
    return word(part == 0 ? "part_pitch" : "part_octave");
}

Ref<NoteField> note_field(lv_obj_t *parent, NoteFieldOptions options)
{
    return make_field<NoteField>(parent, std::move(options));
}

// --- MidiMonitor --------------------------------------------------------------------------------------------------

// The kinds and their ranges are those of MIDI 1.0. Which controller is what isn't said, as makers use them for other things, too
std::string midi_text(const MidiEvent &event, MiddleC middle)
{
    static const char *const words[] = {"midi_note_on", "midi_note_off", "midi_poly_pressure", "midi_control", "midi_program", "midi_pressure", "midi_bend", "midi_clock", "midi_start", "midi_continue", "midi_stop", "midi_sysex", "midi_other"};
    const bool note = event.kind == MidiKind::NoteOn || event.kind == MidiKind::NoteOff || event.kind == MidiKind::PolyPressure;
    const std::string number = note ? note_text(LV_CLAMP(0, event.number, 127), middle) : std::to_string(event.number);
    const std::string says = event.kind == MidiKind::Sysex ? word("midi_sysex", {{"n", std::to_string(event.value)}}) : word(words[static_cast<int>(event.kind)], {{"number", number}, {"value", std::to_string(event.value)}});
    const std::string all = joined({says, event.channel > 0 ? word("midi_channel", {{"channel", std::to_string(event.channel)}}) : std::string(), event.port});
    return event.at.empty() ? all : word("name_and_value", {{"name", event.at}, {"value", all}});
}

static LogViewOptions lines_of(const MidiMonitorOptions &options)
{
    LogViewOptions to;
    to.label = options.label, to.id = options.id;
    for (const MidiEvent &one : options.events) {
        to.lines.push_back(midi_text(one, options.middle_c));
    }
    to.rows = options.rows, to.most = options.most, to.width = options.width;
    return to;
}

MidiMonitor::MidiMonitor(lv_obj_t *parent, MidiMonitorOptions options) : LogView(parent, lines_of(options)), _middle_c(options.middle_c)
{
}

Ref<MidiMonitor> midi_monitor(lv_obj_t *parent, MidiMonitorOptions options)
{
    return make_with<MidiMonitor>(parent, std::move(options));
}

} // namespace arx
