#pragma once

#include <optional>
#include <string>
#include <vector>
#include "ranges.hpp"

// What envelopes and waves look like, as numbers
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit

// One stage of an envelope: it goes from the level before it to its own
struct EnvelopeStage {
    std::string id{};                           // Made from the label if left out
    std::string label{};                        // Left out: the word with its id, for attack, hold, decay, sustain and release
    std::optional<float> time{};                // ms. Left out: it lasts as long as the note is held
    std::optional<float> level{};               // Where it ends, from 0 to 1. Left out: at that of the next one that has one, as a decay ends at the sustain
    bool fixed = false;                         // Its level can't be set: an attack always ends at 1, and a release at 0
    float curve = 0;                            // How it gets there. 0: straight. Up to 1: quickly at first, and then slower. Down to -1: the other way
    std::optional<float> default_time{}, default_level{};       // What they are put back to
    std::optional<float> place{};               // How long it is as a share of its longest, from 0 to 1, where nobody knows the ms. It goes before `time`
    int steps = 0;                              // How many whole steps `place` has. 0: 200
    std::optional<float> default_place{};       // What it is put back to
    int level_steps = 0;                        // How many whole steps its level has. 0: it goes by hundredths
    Says time_says{};                           // What to write in place of its time, or its place: {{0.445, "120 ms"}}, or a function. With words of the app's no number is written, also for a value that has none
    Says level_says{};                          // The same for its level
    bool lasts() const { return !time && !place; }      // As long as the note is held
};

namespace envelopes {

std::vector<EnvelopeStage> adsr(float attack = 10, float decay = 200, float sustain = 0.7f, float release = 300);
std::vector<EnvelopeStage> ahdsr(float attack, float hold, float decay, float sustain, float release);
std::vector<EnvelopeStage> ad(float attack, float decay);

float level_of(const std::vector<EnvelopeStage> &stages, size_t index);         // Where it ends, wherever that comes from
float bend(float share, float curve);           // How far it is on its way to its level after this share of its time, both from 0 to 1

struct Span {                                   // What one stage has of the picture, in shares of it: to the right and upwards
    float from_x = 0, from_y = 0, to_x = 0, to_y = 0;
};
// Every stage with a time has as much room as the others, and takes at least LEAST of it and more by where its time is on the way. One that lasts as long as the note takes HELD of it. So what there is to take hold of is never at one place twice
constexpr float LEAST = 0.15f, HELD = 1;
std::vector<Span> picture_of(const std::vector<EnvelopeStage> &stages, const Travel &times);
Travel way_of(const EnvelopeStage &stage, const Travel &times);         // That of its time, or of its place
Travel level_way(const EnvelopeStage &stage);
float time_share(float width, size_t timed, size_t held);       // The other way: where on the way of its time, or its place, a stage is that is so wide

} // namespace envelopes

// One turn of a wave
enum class WaveShape : uint8_t { None, Sine, Triangle, Saw, SawDown, Square };

namespace waves {

float at(WaveShape shape, float phase);         // From -1 to 1. `phase` in turns: 1.25 is as 0.25. All but the saws and the square begin at 0 and rise, a saw rises from -1 to 1, one down falls, and a square is up first
std::vector<float> samples_of(WaveShape shape, int count, float turns = 1);

struct Column {
    float low = 0, high = 0;
};
Column column_of(const std::vector<float> &samples, double from, double to);        // Between two places, both in samples: 1.5 is in the middle between the second and the third
// The lowest and the highest that each column of a picture has between two places, which are shares of all samples. So none is lost, however many there are, and between two it is straight. What isn't a number counts as 0
std::vector<Column> columns_of(const std::vector<float> &samples, float from, float to, int count);
// Of levels that go from one frequency to another, drawn so that ten times as much is as far everywhere. `even`: they are as many Hz from each other, as a Fourier transform has them. Otherwise they lie as they are drawn
std::vector<Column> spectrum_of(const std::vector<float> &levels, bool even, float low_hz, float high_hz, int count);
float hz_of(size_t level, size_t count, bool even, float low_hz, float high_hz);
size_t first_rise(const std::vector<float> &samples, float through);    // The first that is at or above this after one below. 0 if there is none

} // namespace waves

} // namespace arx
