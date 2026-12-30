#include "../music.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace arx::musical {

// With these all goes by pow() and log(), which the kit calls anyway: not every small platform has exp2() and log2(). SEMITONE is the twelfth root of 2
static constexpr double LN2 = 0.693147180559945309, LN10 = 2.302585092994045684, SEMITONE = 1.0594630943592952646;

// --- Notes --------------------------------------------------------------------------------------------------------

// f = 440 Hz * 2^((n - 69) / 12), and n = 69 + 12 * log2(f / 440 Hz): "MIDI tuning standard" at Wikipedia, and J. Wolfe, "Note names, MIDI numbers and frequencies", University of New South Wales. Both read.
// The MIDI Tuning Standard itself wasn't
float frequency(float note, float reference)
{
    return static_cast<float>(static_cast<double>(reference) * std::pow(SEMITONE, static_cast<double>(note) - 69));
}

float note_at(float hz, float reference)
{
    return hz > 0 && reference > 0 ? static_cast<float>(69 + 12 * std::log(static_cast<double>(hz) / static_cast<double>(reference)) / LN2) : NAN;
}

// c = 1200 * log2(f2 / f1): "Cent (music)" at Wikipedia, read
float cents(float from_hz, float to_hz)
{
    return from_hz > 0 && to_hz > 0 ? static_cast<float>(1200 * std::log(static_cast<double>(to_hz) / static_cast<double>(from_hz)) / LN2) : NAN;
}

std::optional<Near> nearest_note(float hz, float reference)
{
    const float at = note_at(hz, reference);
    if (!std::isfinite(at) || at < -0.5f || at >= static_cast<float>(NOTES) - 0.5f) {
        return {};
    }
    const int note = std::clamp(static_cast<int>(std::floor(at + 0.5f)), 0, NOTES - 1);
    return Near{note, cents(frequency(static_cast<float>(note), reference), hz)};
}

// Note 60 is C3 with some and C4 with others: "Where is middle C?" in the documentation of Windows MIDI Services, read. Of its table, Ableton Live, Logic Pro and Cubase are without a "not verified"
int octave_of(int note, MiddleC middle)
{
    const int from = note >= 0 ? note / 12 : -((11 - note) / 12);
    return from - (middle == MiddleC::C3 ? 2 : 1);
}

int note_of(int in_octave, int octave, MiddleC middle)
{
    return (octave + (middle == MiddleC::C3 ? 2 : 1)) * 12 + in_octave;
}

static int around(int note)
{
    return ((note % 12) + 12) % 12;
}

bool is_black(int note)
{
    static constexpr bool BLACK[] = {false, true, false, true, false, false, true, false, true, false, true, false};
    return BLACK[around(note)];
}

std::string name_of(int note, MiddleC middle, bool flats)
{
    static const char *const SHARP[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, *const FLAT[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    return (flats ? FLAT : SHARP)[around(note)] + std::to_string(octave_of(note, middle));
}

std::optional<int> parse_note(const std::string &text, MiddleC middle)
{
    const auto number = [](const std::string &digits, int &to) {
        const size_t from = !digits.empty() && digits[0] == '-' ? 1 : 0;
        if (digits.size() == from || digits.size() - from > 3 || digits.find_first_not_of("0123456789", from) != std::string::npos) {
            return false;
        }
        to = 0;
        for (size_t i = from; i < digits.size(); i++) {
            to = to * 10 + digits[i] - '0';
        }
        to = from ? -to : to;
        return true;
    };
    const auto fits = [](int note) { return note >= 0 && note < NOTES ? std::optional<int>(note) : std::nullopt; };
    int value = 0;
    if (number(text, value)) {
        return text[0] == '-' ? std::nullopt : fits(value);
    }
    if (text.empty()) {
        return {};
    }
    static constexpr int FROM_A[] = {9, 11, 0, 2, 4, 5, 7};
    const char letter = text[0] >= 'a' && text[0] <= 'g' ? static_cast<char>(text[0] - 'a' + 'A') : text[0];
    if (letter < 'A' || letter > 'G') {
        return {};
    }
    size_t at = 1;
    int by = 0;
    for (const auto &[sign, step] : {std::pair<const char *, int>{"#", 1}, {"\xE2\x99\xAF", 1}, {"b", -1}, {"\xE2\x99\xAD", -1}}) {
        if (!by && text.compare(at, std::strlen(sign), sign) == 0) {
            by = step;
            at += std::strlen(sign);
        }
    }
    // Cb4 is the B below C4, so the octave is that of the letter
    return number(text.substr(at), value) ? fits(note_of(FROM_A[letter - 'A'], value, middle) + by) : std::nullopt;
}

// --- Scales -------------------------------------------------------------------------------------------------------

// The sets of pitch classes in "List of musical scales and modes" at Wikipedia, and for the seven modes also the steps in "Mode (music)" there. Both read
Constants<Mode> modes()
{
    static constexpr Mode all[] = {
        {"major", 7, {0, 2, 4, 5, 7, 9, 11}},          {"minor", 7, {0, 2, 3, 5, 7, 8, 10}},         {"dorian", 7, {0, 2, 3, 5, 7, 9, 10}},          {"phrygian", 7, {0, 1, 3, 5, 7, 8, 10}},      {"lydian", 7, {0, 2, 4, 6, 7, 9, 11}},
        {"mixolydian", 7, {0, 2, 4, 5, 7, 9, 10}},     {"locrian", 7, {0, 1, 3, 5, 6, 8, 10}},       {"harmonic_minor", 7, {0, 2, 3, 5, 7, 8, 11}},  {"melodic_minor", 7, {0, 2, 3, 5, 7, 9, 11}}, {"major_pentatonic", 5, {0, 2, 4, 7, 9}},
        {"minor_pentatonic", 5, {0, 3, 5, 7, 10}},     {"blues", 6, {0, 3, 5, 6, 7, 10}},            {"whole_tone", 6, {0, 2, 4, 6, 8, 10}},         {"chromatic", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    };
    return all;
}

bool Mode::has(int semitones) const
{
    return std::find(notes, notes + count, semitones) != notes + count;
}

const Mode *mode_named(const std::string &id)
{
    for (const Mode &one : modes()) {
        if (id == one.id) {
            return &one;
        }
    }
    return nullptr;
}

std::vector<int> notes_of(int root, const Mode &mode)
{
    std::vector<int> all;
    for (int note = 0; note < 12; note++) {
        if (in_scale(note, root, mode)) {
            all.push_back(note);
        }
    }
    return all;
}

bool in_scale(int note, int root, const Mode &mode)
{
    return mode.has(around(note - root));
}

// --- Levels -------------------------------------------------------------------------------------------------------

// L = 20 * log10(F / F0) dB for an amplitude, and F = F0 * 10^(L / 20): "Decibel" at Wikipedia, read
float decibels(float gain)
{
    return gain > 0 ? static_cast<float>(20 * std::log(static_cast<double>(gain)) / LN10) : -INFINITY;
}

float gain(float decibels)
{
    return static_cast<float>(std::pow(10, static_cast<double>(decibels) / 20));
}

// --- Time ---------------------------------------------------------------------------------------------------------

// A dot adds half of the note, and each one after it half of what the last added: "Dotted note" at Wikipedia. A triplet is three in the time of two: "Tuplet" there. Both read
double quarters(const Length &length)
{
    const int dots = std::clamp(length.dots, 0, 10);
    return 4.0 / std::max(1, length.part) * (2 - 1.0 / static_cast<double>(1 << dots)) * (length.triplet ? 2.0 / 3 : 1);
}

// A minute has 60000 ms, and a tempo of 120 has 500000 us for each quarter, as the default of a MIDI file: "The MIDI File Format" at Kent State University (FF 51), read. RP-001 itself wasn't
double ms_of(double quarters, double tempo)
{
    return tempo > 0 ? quarters * 60000 / tempo : 0;
}

double quarters_of(double ms, double tempo)
{
    return ms * std::max(0.0, tempo) / 60000;
}

// Ticks count in quarters, whatever the signature: the same page (<division>). What is below the line says which part of a whole note a beat is: FF 58 there
int64_t ticks_in_beat(const Signature &signature, int resolution)
{
    return std::max<int64_t>(1, static_cast<int64_t>(std::max(1, resolution)) * 4 / std::max(1, signature.unit));
}

Place place_of(int64_t ticks, const Signature &signature, int resolution)
{
    const int64_t beat = ticks_in_beat(signature, resolution), bar = beat * std::max(1, signature.beats);
    const int64_t bars = ticks >= 0 ? ticks / bar : -((bar - 1 - ticks) / bar), rest = ticks - bars * bar;
    return {bars + 1, static_cast<int>(rest / beat) + 1, static_cast<int>(rest % beat)};
}

int64_t ticks_of(const Place &place, const Signature &signature, int resolution)
{
    const int64_t beat = ticks_in_beat(signature, resolution);
    return ((place.bar - 1) * std::max(1, signature.beats) + place.beat - 1) * beat + place.tick;
}

std::string text_of(const Place &place, bool ticks)
{
    return std::to_string(static_cast<int>(std::clamp<int64_t>(place.bar, INT32_MIN, INT32_MAX))) + "." + std::to_string(place.beat) + (ticks ? "." + std::to_string(place.tick) : "");
}

double ms_of_ticks(int64_t ticks, double tempo, int resolution)
{
    return ms_of(static_cast<double>(ticks) / std::max(1, resolution), tempo);
}

// The mean of the time between the taps, so that one that is a little off counts little. How many count, and after which pause it begins anew, are the kit's own choice
std::optional<float> Taps::tap(int64_t ms)
{
    if (!_at.empty() && (ms <= _at.back() || ms - _at.back() > PAUSE)) {
        _at.clear();
    }
    _at.push_back(ms);
    if (count() > MOST) {
        _at.erase(_at.begin());
    }
    return count() < 2 ? std::nullopt : std::optional<float>(static_cast<float>(60000.0 * (count() - 1) / static_cast<double>(_at.back() - _at.front())));
}

// --- Values of MIDI -----------------------------------------------------------------------------------------------

// Min-Center-Max Scaling: MIDI Association and AMEI, M2-115-U "MIDI 2.0 Bit Scaling and Resolution", version 1.0.2, 3.3.1 and 3.4.1. Read there, and test/music holds it to its tables 5 to 8.
// Not for registered controllers from 0 to 31, whose values are numbers of something: those are only shifted (section 4)
uint32_t scale_up(uint32_t value, int from_bits, int to_bits)
{
    const int more = to_bits - from_bits;
    if (from_bits < 1 || to_bits > 32 || more <= 0) {
        return value;
    }
    if (from_bits == 1) {                       // On is all of it
        return !value ? 0 : to_bits == 32 ? UINT32_MAX : (1u << to_bits) - 1;
    }
    uint32_t to = value << more;
    if (value <= 1u << (from_bits - 1)) {
        return to;
    }
    const int repeated = from_bits - 1;         // All but the highest bit fill what is below, again and again
    uint32_t rest = value & ((1u << repeated) - 1);
    rest = more > repeated ? rest << (more - repeated) : rest >> (repeated - more);
    for (; rest; rest >>= repeated) {
        to |= rest;
    }
    return to;
}

uint32_t scale_down(uint32_t value, int from_bits, int to_bits)
{
    const int less = from_bits - to_bits;
    return less <= 0 || less > 31 ? value : value >> less;
}

uint32_t scaled(uint32_t value, int from_bits, int to_bits)
{
    return to_bits > from_bits ? scale_up(value, from_bits, to_bits) : scale_down(value, from_bits, to_bits);
}

// --- Where keys lie -----------------------------------------------------------------------------------------------

static int whites_until(int note)               // From note 0 on
{
    static constexpr int BEFORE[] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
    const int octave = note >= 0 ? note / 12 : -((11 - note) / 12);
    return octave * 7 + BEFORE[around(note)];
}

Board::Board(int from, int to) : _from(std::clamp(from, 0, NOTES - 1)), _to(std::clamp(to, _from, NOTES - 1))
{
    _from -= is_black(_from) ? 1 : 0;
    _to += is_black(_to) ? 1 : 0;
    _whites = whites_until(_to + 1) - whites_until(_from);
}

int Board::before(int note) const
{
    return whites_until(note) - whites_until(_from);
}

float Board::middle(int note) const
{
    return (static_cast<float>(before(note)) + (is_black(note) ? 0 : 0.5f)) / static_cast<float>(_whites);
}

int Board::under(float x, float up) const
{
    if (!(x >= 0 && x < 1 && up >= 0 && up <= 1)) {
        return -1;
    }
    const float at = x * static_cast<float>(_whites);
    int found = -1;
    for (int note = _from; note <= _to; note++) {
        const float left = static_cast<float>(before(note));
        if (is_black(note) ? up >= 1 - BLACK && std::fabs(at - left) <= BLACK / 2 : found < 0 && at >= left && at < left + 1) {
            found = note;
        }
    }
    // The one that lies over the right edge of a white one comes after it
    return found;
}

float Board::pitch(float x) const
{
    if (!std::isfinite(x)) {
        return static_cast<float>(_from);
    }
    x = std::clamp(x, -1.0f, 2.0f);
    int note = _from;
    while (note < _to - 1 && middle(note + 1) < x) {
        note++;
    }
    while (_to > _from && middle(note) > x && note > _from - 1) {       // Before the middle of the first one it goes on as from the note below
        note--;
    }
    if (_to > _from && note == _to - 1 && x > middle(_to)) {
        note = _to;
    }
    const float low = middle(note), high = middle(note + 1);
    return static_cast<float>(note) + (x - low) / (high - low);
}

// --- MIDI Polyphonic Expression -----------------------------------------------------------------------------------

namespace mpe {

// M1-100-UM, version 1.1 of 14 April 2022, read: 2.2.1 for the zones and their message, 2.2.5 for the ranges of bends, 2.2.8 and A.4.3 for controller 74, 2.4 for what is sent before a note, A.3 for channels, and appendix B
// for examples of zones, which test/music holds this to
int manager_of(Zone zone)
{
    return zone == Zone::Lower ? 1 : 16;
}

// "The most recent message shall take precedence", and "if this results in a Zone having no Member Channels, that Zone shall be deactivated". The manager of a zone that isn't there can be a member of the other
Zones configured(Zones now, Zone zone, int members)
{
    members = std::clamp(members, 0, 15);
    int &mine = zone == Zone::Lower ? now.lower : now.upper, &other = zone == Zone::Lower ? now.upper : now.lower;
    mine = members;
    other = !members ? other : members >= 14 ? 0 : std::min(other, 14 - members);
    return now;
}

std::vector<int> members_of(const Zones &zones, Zone zone)
{
    std::vector<int> all;
    const int count = std::clamp(zone == Zone::Lower ? zones.lower : zones.upper, 0, 15);
    for (int i = 1; i <= count; i++) {
        all.push_back(zone == Zone::Lower ? 1 + i : 16 - i);
    }
    return all;
}

static Message message(int kind, int channel, int first, int second, int count = 3)
{
    Message one;
    one.bytes[0] = static_cast<uint8_t>(kind | (std::clamp(channel, 1, 16) - 1));
    one.bytes[1] = static_cast<uint8_t>(std::clamp(first, 0, 127));
    one.bytes[2] = static_cast<uint8_t>(count > 2 ? std::clamp(second, 0, 127) : 0);
    one.count = count;
    return one;
}

// A registered parameter: controllers 101 and 100 choose it, and 6 sets it
static std::vector<Message> registered(int channel, int parameter, int value)
{
    return {message(0xB0, channel, 101, 0), message(0xB0, channel, 100, parameter), message(0xB0, channel, 6, value)};
}

std::vector<Message> configuration(Zone zone, int members)
{
    return registered(manager_of(zone), 6, std::clamp(members, 0, 15));
}

std::vector<Message> bend_range(int channel, int semitones)
{
    return registered(channel, 0, std::clamp(semitones, 0, MOST_BEND));
}

Message note_on(int channel, int note, int velocity)
{
    return message(0x90, channel, note, std::clamp(velocity, 1, 127));      // 0 would be an end
}

Message note_off(int channel, int note, int velocity)
{
    return message(0x80, channel, note, velocity);
}

Message bend(int channel, float semitones, int range)
{
    const int all = bend_of(semitones, range);
    return message(0xE0, channel, all & 127, all >> 7);         // The lower seven bits come first
}

Message pressure(int channel, float pressure)
{
    return message(0xD0, channel, in_seven(pressure), 0, 2);
}

Message slide(int channel, float slide)
{
    return message(0xB0, channel, SLIDE, in_seven(slide));
}

static int whole(double number)
{
    return static_cast<int>(std::floor(number + 0.5));
}

int bend_of(float semitones, int range)
{
    range = std::clamp(range, 0, MOST_BEND);
    if (!range || !std::isfinite(semitones)) {
        return 8192;
    }
    return std::clamp(whole(8192 + static_cast<double>(std::clamp(semitones, -static_cast<float>(range), static_cast<float>(range))) / range * 8192), 0, 16383);
}

float semitones_of(int bend, int range)
{
    return static_cast<float>((std::clamp(bend, 0, 16383) - 8192) / 8192.0 * std::clamp(range, 0, MOST_BEND));
}

int in_seven(float share)
{
    return std::isfinite(share) ? whole(static_cast<double>(std::clamp(share, 0.0f, 1.0f)) * 127) : 0;
}

Channels::Channels(std::vector<int> members)
{
    for (const int one : members) {
        _all.push_back({one});
    }
}

int Channels::take(int note)
{
    One *best = nullptr;
    for (One &one : _all) {
        const bool same = one.notes == 0 && one.last_note == note, best_same = best && best->notes == 0 && best->last_note == note;
        if (!best || (same && !best_same) || (same == best_same && (one.notes < best->notes || (one.notes == best->notes && one.freed < best->freed)))) {
            best = &one;
        }
    }
    if (!best) {
        return 0;
    }
    best->notes++;
    best->last_note = note;
    return best->channel;
}

void Channels::give_back(int channel, int note)
{
    for (One &one : _all) {
        if (one.channel == channel && one.notes > 0) {
            one.notes--;
            one.last_note = note;
            one.freed = ++_count;
        }
    }
}

int Channels::sounding(int channel) const
{
    for (const One &one : _all) {
        if (one.channel == channel) {
            return one.notes;
        }
    }
    return 0;
}

float bend_at(const Board &board, int note, float began, float x)
{
    const float beside = std::clamp(board.pitch(began) - static_cast<float>(note), -1.0f, 1.0f), by = board.pitch(x) - static_cast<float>(note), far = std::fabs(by);
    const float left = far <= 1 ? 1 : far >= 3 ? 0 : (3 - far) / 2;
    return by - beside * left;
}

float slide_at(float began, float up, bool relative)
{
    up = std::isfinite(up) ? std::clamp(up, 0.0f, 1.0f) : 0.5f;
    if (!relative) {
        return up;
    }
    began = std::isfinite(began) ? std::clamp(began, 0.0f, 1.0f) : 0.5f;
    return up < began ? 0.5f * up / began : up > began ? 0.5f + 0.5f * (up - began) / (1 - began) : 0.5f;
}

} // namespace mpe

} // namespace arx::musical
