#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "constants.hpp"

// Notes, levels, tempo, bars, and the values of MIDI. Each formula says where it is from in src/music.cpp
namespace arx {

// What the note with the number 60 is called. Makers differ: it is a C everywhere, and the number behind it isn't in MIDI's specification
enum class MiddleC : uint8_t {
    C3,             // Ableton Live, Logic Pro, Cubase
    C4,             // Scientific pitch notation: A above it is A4
};

// This needs only the standard library, not LVGL or the rest of the kit
namespace musical {

constexpr int NOTES = 128;
constexpr float A4 = 440;                       // Hz, of note 69

// --- Notes ---
float frequency(float note, float reference = A4);              // In Hz. Half a note is 50 cents
float note_at(float hz, float reference = A4);                  // The other way. NAN if that isn't above 0
float cents(float from_hz, float to_hz);
struct Near {
    int note = 0;
    float cents = 0;                            // From that note, from -50 to 50
};
std::optional<Near> nearest_note(float hz, float reference = A4);       // Nothing beyond the notes that there are
int octave_of(int note, MiddleC middle);        // -2 for note 0 where note 60 is C3
int note_of(int in_octave, int octave, MiddleC middle);         // May be one that there isn't
bool is_black(int note);
std::string name_of(int note, MiddleC middle, bool flats = false);      // "C#3", or "Db3". Always with these letters: what people read has words of its own
// "C#3", "db3", "F♯-1", "Cb4" and "61". Nothing for what isn't a note from 0 to 127
std::optional<int> parse_note(const std::string &text, MiddleC middle);

// --- Scales ---
struct Mode {
    const char *id;                             // Such as harmonic_minor, which is also the id of its word
    int count;
    int8_t notes[12];                           // The first `count`: from its root, in semitones
    bool has(int semitones) const;              // From its root, 0 to 11
};
Constants<Mode> modes();
const Mode *mode_named(const std::string &id);  // nullptr if there is none
std::vector<int> notes_of(int root, const Mode &mode);          // From 0, which is C, to 11, in their order
bool in_scale(int note, int root, const Mode &mode);

// --- Levels ---
float decibels(float gain);                     // Of an amplitude. 0 is minus infinity
float gain(float decibels);

// --- Time ---
struct Length {                                 // Of a note
    int part = 4;                               // Of a whole one: 4 is a quarter
    int dots = 0;
    bool triplet = false;
};
double quarters(const Length &length);          // How many quarters that is
double ms_of(double quarters, double tempo);    // `tempo`: quarters in a minute
double quarters_of(double ms, double tempo);

struct Signature {
    int beats = 4, unit = 4;                    // 6 and 8 for 6/8. Its beat is the note below the line
};
struct Place {
    int64_t bar = 1;                            // From 1. The one before the first is 0
    int beat = 1;                               // From 1
    int tick = 0;                               // From 0
};
constexpr int RESOLUTION = 480;                 // Ticks in a quarter, if nobody says it
int64_t ticks_in_beat(const Signature &signature, int resolution);      // At least 1
Place place_of(int64_t ticks, const Signature &signature = {}, int resolution = RESOLUTION);
int64_t ticks_of(const Place &place, const Signature &signature = {}, int resolution = RESOLUTION);
std::string text_of(const Place &place, bool ticks = true);     // "3.2.120"
double ms_of_ticks(int64_t ticks, double tempo, int resolution = RESOLUTION);

// A tempo from taps. Here time is the subject, and who calls says when each was: it asks no clock
class Taps {
public:
    static constexpr int MOST = 8;              // Taps that count: the last ones
    static constexpr int64_t PAUSE = 2000;      // ms. After a longer one it begins anew, so 30 is the slowest
    std::optional<float> tap(int64_t ms);       // The tempo from the second tap on
    int count() const { return static_cast<int>(_at.size()); }
    void forget() { _at.clear(); }

private:
    std::vector<int64_t> _at;
};

// --- Values of MIDI, by how many bits they have: 7, 14, 16 or 32 ---
// Lowest, middle and highest stay what they are: for controllers, velocity, pressure and pitch bend
uint32_t scale_up(uint32_t value, int from_bits, int to_bits);
uint32_t scale_down(uint32_t value, int from_bits, int to_bits);
uint32_t scaled(uint32_t value, int from_bits, int to_bits);            // Whichever way

// --- Where keys lie ---
// The keys from one note to another, across a width from 0 to 1. What draws keys, lets notes fall on them or bends between them goes by this, so with the same two notes they lie over each other
class Board {
public:
    Board(int from = 48, int to = 72);          // An end that is black gets the white one beyond it
    int from() const { return _from; }
    int to() const { return _to; }
    int keys() const { return _to - _from + 1; }
    int whites() const { return _whites; }
    int before(int note) const;                 // How many white ones lie to the left of it. A black one lies over the edge there
    float middle(int note) const;               // From 0 to 1. Also of notes beyond its ends, as if it went on
    // Which key a finger is on: `up` from 0, the edge towards the player, to 1. The black ones are over the others and reach down to 0.4. -1 beside them
    int under(float x, float up) const;
    float pitch(float x) const;                 // Between the middles of two keys it is straight, so 60.5 is halfway from C to C sharp. Of the 12 notes some lie farther from each other than others
    static constexpr float BLACK = 0.6f;        // How wide a black one is, of a white one, and how far down it reaches

private:
    int _from, _to, _whites;
};

// --- MIDI Polyphonic Expression ---
// Each note has a channel of its own, so that it can be bent, pressed and moved by itself. After the MIDI Association's M1-100-UM, version 1.1. All of it is numbers that an app can send: the kit
// sends nothing
namespace mpe {

constexpr int BEND = 48, MANAGER_BEND = 2, MOST_BEND = 96;      // Semitones, if nobody says it, and at most
constexpr int SLIDE = 74;                       // The controller for up and down a key
constexpr int MIDDLE = 64;                      // Its middle, and a velocity that nobody measured

enum class Zone : uint8_t { Lower, Upper };
struct Zones {                                  // How many member channels each has. 0: it isn't there
    int lower = 15, upper = 0;
};
Zones configured(Zones now, Zone zone, int members);    // As a receiver has it after that message: the newer one takes channels from the other
int manager_of(Zone zone);                      // 1 or 16
std::vector<int> members_of(const Zones &zones, Zone zone);     // Channels from 1 to 16, from the one beside its manager on

struct Message {                                // Bytes as they are sent
    uint8_t bytes[3] = {};
    int count = 3;
};
std::vector<Message> configuration(Zone zone, int members);     // To its manager
std::vector<Message> bend_range(int channel, int semitones);    // To one channel. A zone's members have to have the same
Message note_on(int channel, int note, int velocity);           // From 1 to 127
Message note_off(int channel, int note, int velocity);
Message bend(int channel, float semitones, int range);
Message pressure(int channel, float pressure);                  // From 0 to 1
Message slide(int channel, float slide);

int bend_of(float semitones, int range);        // 14 bits: 8192 is none. Beyond the range it is its end
float semitones_of(int bend, int range);
int in_seven(float share);                      // From 0 to 1 as 0 to 127

// Which channel a new note gets, after its appendix A.3: one that is free and had this note last, else the one with the fewest notes, and of those the one that has been free for longest. It counts, and
// asks no clock
class Channels {
public:
    explicit Channels(std::vector<int> members = members_of({}, Zone::Lower));
    int take(int note);                         // 0 without any member
    void give_back(int channel, int note);
    int sounding(int channel) const;            // How many notes it has now

private:
    struct One {
        int channel;
        int notes = 0, last_note = -1;
        uint32_t freed = 0;
    };
    std::vector<One> _all;
    uint32_t _count = 0;
};

// What one finger on such a keybed is. From where it came down on, its bend is 0, so that nobody has to hit the middle of a key. What it was beside that is evened out on the way: from three semitones on, the middle
// of a key is that very note
struct Touched {
    int note = 60;
    float bend = 0;                             // Semitones
    float slide = 0.5f;                         // From 0, the edge towards the player, to 1
    std::optional<float> pressure{};            // From 0 to 1. Nothing: the hardware doesn't say
};
float bend_at(const Board &board, int note, float began, float x);              // Of a finger that came down on this note at `began`
float slide_at(float began, float up, bool relative);           // `relative`: where it came down is the middle, and the ends are the ends

} // namespace mpe

} // namespace musical

} // namespace arx
