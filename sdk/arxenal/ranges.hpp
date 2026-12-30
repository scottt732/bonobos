#pragma once

#include <cstdint>             // GCC for a chip has it from nowhere else
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// A value on its way from the lowest to the highest: where it is, where a step leads, and which values matter
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit

// How values lie on the way. With one, a range has a whole number of steps, and is at one of them: that number is where it is, and the value follows from it. Without one it goes by `step`
enum class ScaleKind : uint8_t {
    Unsaid,         // No scale: as far as `step` each time
    Even,           // As far from 1 to 2 as from 2 to 3
    Log,            // As far from 1 to 10 as from 10 to 100: frequencies, lengths of time. Only with min above 0
    Points,         // Straight between points that say themselves where they are
};
struct ScalePoint {
    double at = 0;                  // A share of the way, from 0 to 1. Not a float, so that 0.8 is where step 160 of 200 is
    double value = 0;
};
struct ValueScale {
    ScaleKind kind = ScaleKind::Unsaid;
    std::vector<ScalePoint> points{};           // Rising in both, the first at 0 and the last at 1. Their values are min and max
    float min = 0, max = 1;                     // Of the range that has it
    ValueScale() = default;
    ValueScale(ScaleKind kind) : kind(kind) {}
    ValueScale(std::initializer_list<ScalePoint> points) : ValueScale(std::vector<ScalePoint>(points)) {}
    ValueScale(std::vector<ScalePoint> points) : kind(ScaleKind::Points), points(std::move(points)) {}
};

// The arithmetic of steps. Others hold themselves to the same: ../catalogue/cases/scales.json
namespace scales {

constexpr int STEPS = 200;                      // If nobody says how many
constexpr int MOST_STEPS = 1000000;
// For this range. One that can't be is even: a logarithm from 0 on, and points that don't rise, or don't begin at 0 and end at 1
ValueScale fitted(ValueScale scale, float min, float max);
float share_of(const ValueScale &scale, float value);           // How far on the way that is, from 0 to 1
float value_of(const ValueScale &scale, float share);
float value_at(const ValueScale &scale, int steps, int at);     // The value of a step, from 0 to `steps`
int step_at(int steps, float share);                            // The step nearest to there. In the middle between two it is the lower one: that is less than a hundred thousandth of a step beside it, too
int at_of(const ValueScale &scale, int steps, float value);     // The step nearest to a value, on the way and by the same rule
int nudged(int steps, int at, int by);                          // As far as there are any

} // namespace scales

// A value that matters, such as 0 dB or the middle of a pan. It is always on a step: one that lies between two is at the nearest, and with a scale that step has its value from then on
struct Mark {
    std::optional<float> value{};
    std::string word{};             // Such as "Middle"
    std::optional<int> at{};        // Or its step, on a range with a scale. It goes before the value
};

// What to write in place of the number: "Saw", or "1/8"
struct Said {
    float value = 0;
    std::string text{};
};
struct Says {
    std::vector<Said> these{};                          // As data. A value that isn't among them is written as a number
    std::function<std::string(float)> by{};             // Or asked for. Nothing: the number
    Says() = default;
    Says(std::initializer_list<Said> these) : these(these), _listed(true) {}
    Says(std::vector<Said> these) : these(std::move(these)), _listed(true) {}
    template <class F, class = decltype(std::string(std::declval<F &>()(0.0f)))> Says(F by) : by(std::move(by)) {}
    std::string operator()(float value) const;
    explicit operator bool() const { return by || !these.empty(); }
    // The app has words, also if there are none in the list yet: an empty list isn't the same as none
    bool given() const { return by || _listed; }
    // The app's own words for this very value, where only those count. Nothing: it has no words at all, and the kit writes its number. Empty: it has some, and none for this value, as after a hand has moved it. `way`: what the
    // component makes of a value that it is given, so that a text for one beyond the end is that of the end
    std::optional<std::string> own(float value, const std::function<float(float)> &way = {}) const;

private:
    bool _listed = false;
};
// Whether two numbers are the same value: within a millionth of it, or a millionth if it is below 1. Before anything is rounded
bool same_value(float a, float b);

// Where what is lit on a track begins
enum class FillFrom : uint8_t {
    Zero,           // At 0 if the scale goes from below it to above it, and else at the lowest value
    Start,          // At the lowest value, always
    None,           // Nothing is lit
};

// The way of one range, with or without a scale
class Travel {
public:
    Travel() = default;
    Travel(float min, float max, float step, ValueScale scale = {}, int steps = 0, std::vector<Mark> marks = {});

    float min() const { return _scale.min; }
    float max() const { return _scale.max; }
    float step() const { return _step; }                // Without a scale how far one goes. With one only how exact a value is written
    bool scaled() const { return _steps > 0; }
    int steps() const { return _steps; }                // 0 without a scale
    const ValueScale &scale() const { return _scale; }
    const std::vector<Mark> &marks() const { return _marks; }       // From the lowest on, each with its value, and with its step if there is a scale. Two on one step are one
    int count() const;                                  // About how many steps go all the way

    // How exact a value is written there. With a scale it is as exact as it takes to tell it from the next step, and has no zeros at its end: 20.7, 8148 and 1000. Without one it is the step
    float exact(float value) const;

    float share(float value) const { return scales::share_of(_scale, value); }
    float place(float value) const { return scaled() ? static_cast<float>(at(value)) / static_cast<float>(_steps) : share(value); }      // Where that is drawn: at its step, also a value or a mark that lies between two
    int at(float value) const { return scales::at_of(_scale, _steps, value); }      // Only with a scale, as the next
    float value(int at) const;                          // One with a mark has the very value of that: 1000 Hz, and not the 990.9 that the step would have
    float fit(float value) const;                       // To a step
    // What somebody sent, or said that it is. With a scale it stays as it is, also between two steps: `at` is the nearest one, and a turn goes on from there. Without one it goes to a step. What isn't a number is `otherwise`
    float taken(float value, float otherwise) const;
    float under(float share) const;                     // What a finger means there
    float moved(float from, int by) const;              // So many steps on, as far as there are any
    // The same by a dial, that many steps which go `each` times as far. It stops on a mark, and one more step in the same direction goes on from it: `leaving` is that direction, or 0, and is kept from
    // one turn to the next. So three steps one by one lead to where three at once do
    float turned(float from, int steps, int each, int &leaving) const;
    const Mark *mark_at(float value) const;             // nullptr if it is on none

private:
    double step_at(float value) const;                  // Without a scale: how many whole steps from the lowest value that is
    float value_of(double steps) const;                 // And the other way. Exactly the number that somebody would write for it
    float _step = 1;
    double _each = 1, _low = 0;                         // The step and the lowest value, as they were meant
    int _steps = 0;
    ValueScale _scale;
    std::vector<Mark> _marks;
};

// What is lit while the value is at `share` of the way, also in shares. `from` a value of its own, such as that of a mark, goes before `fill`, but not before None
struct Lit {
    float from = 0, to = 0;
};
Lit lit(const Travel &way, float share, FillFrom fill, std::optional<float> from = {});

// From when on a control with a place of its own has the value. While nobody knows the value it is always at once
enum class TakesHold : uint8_t {
    Pickup,         // From where it reaches the value or goes past it on. Until then the way there shows
    Jump,           // As soon as a hand moves it: the value goes to where it is
    Scaled,         // As soon as a hand moves it, and the value doesn't jump: it goes by a share of the way that is left
};

// A fader or a dial in the hand that can't be moved for it, such as one without a motor after other values were recalled. Where it stands and what the value is are two things then. The rule is that of xlinx's device libraries,
// so that a fader does the same here and behind an engine. A value that isn't there is one that nobody knows
class Pickup {
public:
    static constexpr float TOUCH = 0.02f;               // Of its way: so far a hand has to move it. One at rest trembles, and hardware says by itself where it stands when it is plugged in

    bool is_there() const { return _at.has_value(); }
    float at() const { return _at.value_or(0); }
    bool has_it() const { return _has; }                // The value follows it
    int way(const Travel &way, std::optional<float> value, TakesHold how = TakesHold::Pickup) const;      // Where it has to go: 1 for up, -1 for down, and 0 if it has the value, isn't there, or has to go nowhere for it
    // It is there now. True: the value is to be target(). A value between two steps counts as its nearest one: a control that comes to that has the value, and leaves it as it is
    bool moved(const Travel &way, float to, std::optional<float> value, TakesHold how = TakesHold::Pickup);
    float target(const Travel &way) const;              // What the value is while it has it
    void value_is(const Travel &way, std::optional<float> value);       // By somebody else. It keeps it only where that is its target. That nobody knows it is no reason to let go
    void lies(const Travel &way, float at, std::optional<float> value);         // It is there now, and there is nothing that it may change: only to remember. Where the value is it has it
    void let_go();                                      // It has to be moved again
    void forget() { *this = {}; }

private:
    struct Bend {
        float at, value;                                // Where it was taken, and where the value was then, in shares of the way
    };
    std::optional<float> _at{}, _rest{};                // _rest: where it was when it last held nothing
    std::optional<Bend> _bend{};                        // Without one the two are together
    float _goal = 0;                                    // What the value was to be last
    bool _has = false;
};

// The numbers to write beside a track: those of the points of a scale, powers of ten on a logarithmic one and what is between them if there is room, or else round ones. At most so many
std::vector<float> ruled(const Travel &way, int most);

} // namespace arx
