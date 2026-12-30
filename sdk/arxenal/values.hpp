#pragma once

#include "core.hpp"
#include "measures.hpp"
#include "ranges.hpp"

// Numbers: to set, and to look at
namespace arx {

// What a number can have besides its ends and its step. Options have the same
struct Ways {
    std::vector<Mark> marks{};
    ValueScale scale{};
    int steps = 0;
    Maybe default_value{};
    Says says{};
    bool only_says = false;
    bool sprung = false;
    Maybe pickup{};
    bool passing = false;
    TakesHold takes_hold = TakesHold::Pickup;
    bool known = true;
    bool must_reach = false;
};

// A number between two others. The dial changes it once it is held. With marks it stops on each: one more step in the same direction goes on. What others send goes as far as it says, and the
// answer says when it is on one. With a scale it has whole steps: at() is where it is, and its value is that of this step
class Ranged : public Component {
public:
    float value() const { return _value; }              // The lowest one while nobody knows it
    bool known() const { return _known; }
    int at() const { return _way.scaled() ? _way.at(_value) : -1; }     // The step that it is on, or -1 without a scale
    float shown() const;                                // On its way to value()
    float min() const { return _way.min(); }
    float max() const { return _way.max(); }
    const Travel &way() const { return _way; }
    // Both at once, such as after other values were recalled: the value is this, and the control in the hand stands there. It didn't go past the value on its way, so it has it only if it stands on it. Doesn't call back
    void set_value(float value, Maybe control);
    void set_value(float value);                        // Doesn't call back. It is taken as it is, also between two steps: at() is the nearest one, and a turn goes on from there. What isn't a number changes nothing
    void set_at(int at);                                // The same by the step. Without a scale it does nothing
    void reset();                                       // Back to its default, as if a person did it
    void set_range(float min, float max, float step);
    void set_marks(std::vector<Mark> marks);
    void set_says(Says says) { set_says(std::move(says), _ways.only_says); }
    void set_says(Says says, bool only);                // `only`: as the option only_says
    // Where the control in the hand stands now, as the app hears from it. From when on the value follows it, as if a person changed it here, takes_hold() says. While this is disabled or hidden it changes nothing, and has to be moved
    // again after that. Nothing: there is no such control
    void control_at(Maybe at);
    TakesHold takes_hold() const { return _ways.takes_hold; }
    void set_takes_hold(TakesHold how);                 // Counts from now on, and not for what a hand did before. What it has it keeps
    bool must_reach() const { return _ways.must_reach; }
    void set_must_reach(bool must);                     // The same: from now on
    void set_unknown() { forget_value(); }              // Nobody knows the value any more. A control in the hand that has it keeps it
    const Pickup &pickup() const { return _pickup; }
    void nudge(int steps);                              // As if someone turned, but without stopping on a mark
    void on_change(std::function<void(float)> told) { _on_change = std::move(told); }
    void without_time() { _without_time = true; }       // As a part of something new: goes_by_time()
    std::string text() const { return _known ? words(_value) : "--"; }        // As it is written, with its unit. Empty with only_says, while there are no words for it
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void taken() override { _leaving = 0; }
    void lost() override;                               // The control in the hand has to be moved again
    void covered() override;                            // The same
    void let_go() override;                             // One that is sprung goes back
    bool lets_go_by_itself() const override { return goes_by_time() && !_without_time && !_ways.sprung; }     // A hand lets go of a spring, and no time
    std::string reads() const override;                 // While the control in the hand is somewhere else, where that is and which way it has to go
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Ranged(lv_obj_t *parent, std::string id, std::string label, float value, float min, float max, float step, std::string unit,
           std::function<void(float)> on_change, Ways ways = {});
    void forget_value();
    Result perform(const std::string &id, const Operation &operation) override;
    void put(float value, bool glide);                  // From a person: calls back if it is another one
    void point(float share, bool glide);                // The same by a finger that is there on the way
    // The same by one that drags. Where the control in the hand has to reach the value a finger takes that, and the value only from where it reaches it on. Whether it does is settled when it comes down: while there is no such control, or
    // nobody knows the value, it drags the value until it lifts, whatever is known meanwhile
    void drag_begins(float share);                      // It came down there, which isn't going past the value
    void drag(float share);
    bool dragged_control() const { return _by_cap; }        // That is what the finger that dragged last had
    TakesHold hold_way() const { return _ways.must_reach ? TakesHold::Pickup : _ways.takes_hold; }
    int control_way() const { return _pickup.way(_way, known_value(), hold_way()); }        // Where the control in the hand has to go, if that is to be seen: 1 for up, -1 for down
    float fraction(float value) const { return _way.place(value); }
    float drawn() const { return _way.scaled() ? _shown.now() / static_cast<float>(_way.steps()) : fraction(_shown.now()); }        // How far on the way it is drawn now
    virtual bool goes_by_time() const { return false; }     // Lets go after a while, and goes further when it is turned fast. For the old ones: nothing new gets that
    std::string words(float value) const;
    std::string heard(float value) const { return words(value).empty() ? word("not_known") : words(value); }      // The same for who doesn't see it: something has to be there
    std::string widest() const;
    bool widest_goes_by_value() const { return static_cast<bool>(_ways.says.by); }      // A function may say something longer than what widest() asks it for
    bool sprung() const { return _ways.sprung; }
    float rest() const;                                 // Where it goes back to: its default, or else 0, or the lowest value. Exactly that, also where no step is

private:
    std::optional<float> known_value() const { return _known ? std::optional<float>(_value) : std::nullopt; }
    float place() const { return _way.scaled() ? static_cast<float>(at()) : _value; }       // What is on its way when it changes: with a scale its step
    void land(float value, bool glide, int leaving = 0);

    std::function<void(float)> _on_change;
    Ways _ways;
    Travel _way;
    float _value;
    std::string _unit;
    Tween _shown;                                       // Of place()
    uint32_t _turned = 0;
    bool _up = true, _without_time = false, _known = true;
    bool _by_cap = false;                               // The finger that drags has the control, and not the value
    Pickup _pickup;
    int _leaving = 0;                                   // The dial came to a mark in this direction, and the next step in it only goes on from there
};

struct SliderOptions {
    std::string label{};        // Above the track, with the value. Left out: only the track
    std::string id{};
    Maybe value = 0;            // Nothing: nobody knows it. It is no 0 then, and shows as --
    float min = 0, max = 100, step = 1;
    std::string unit{};
    const Icon *icon = nullptr;
    FillFrom fill = FillFrom::Zero;         // Where what is lit begins
    Maybe fill_from{};              // Or at this value, such as that of a mark
    int width = FILL;
    std::function<void(float)> on_change{};
    std::vector<Mark> marks{};      // Values that matter, each on a step. They are drawn, and the dial stops on them: one more step goes on
    ValueScale scale{};             // ScaleKind::Log or Even, or points: {{0, -60}, {0.75, 0}, {1, 6}}, whose ends are min and max
    int steps = 0;                  // How many whole steps that has. 0: 200. Then `step` only is how exact a value is written
    Maybe default_value{};          // What it starts with, or is put back to: reset()
    Says says{};                    // What to write in place of the number: {{0, "Sine"}, {1, "Saw"}}, or a function
    bool only_says = false;         // The number means nothing to a person, as it is only a place: nothing is written for a value that `says` has no words for
    bool passing = false;           // Of the moment, such as how far a song is, for others: who keeps how a page is leaves it out
    bool must_reach = false;        // A jump would do harm, as with a heater: a control in the hand has to reach the value first, that of others as well as `pickup`, whatever anybody has chosen for it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Slider final : public Ranged {
public:
    Slider(lv_obj_t *parent, SliderOptions options);

protected:
    bool goes_by_time() const override { return true; }
    void relabeled() override { _bare = label().empty(); }
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;

private:
    Box track() const;
    int below() const;                  // The words of its marks
    const Icon *_icon;
    bool _bare;
    FillFrom _fill;
    Maybe _fill_from;
};
Ref<Slider> slider(lv_obj_t *parent, SliderOptions options);

struct FaderOptions {
    std::string label{};            // Below it
    std::string id{};
    Maybe value = 0;                // Nothing: nobody knows it. It is no 0 then, and shows as --
    float min = 0, max = 100, step = 1;
    std::string unit{};
    int length = 0;                 // Of its way, in pixels. 0: 240 on a 466 pixel screen
    bool ruler = false;             // Numbers beside it
    bool shows_value = true;        // Above it
    bool shows_label = true;        // Off: the label is only for others
    Tone tone = Tone::Primary;
    FillFrom fill = FillFrom::Start;         // Where what is lit begins
    Maybe fill_from{};              // Or at this value, such as that of a mark
    int width = NATURAL;
    bool sprung = false;            // It goes back to default_value, or else to 0, when a hand lets go of it: a pitch wheel
    Maybe pickup{};                 // Where the control in the hand stands, if that has no motor: Ranged::control_at()
    TakesHold takes_hold = TakesHold::Pickup;       // From when on that has the value. While nobody knows the value always at once
    std::function<void(float)> on_change{};
    std::function<void(float at)> on_control{};     // With `pickup`: a finger took the hollow cap, and let go of it there before it had reached the value
    std::vector<Mark> marks{};      // Values that matter, each on a step. They are drawn, and the dial stops on them: one more step goes on
    ValueScale scale{};             // ScaleKind::Log or Even, or points: {{0, -60}, {0.75, 0}, {1, 6}}, whose ends are min and max
    int steps = 0;                  // How many whole steps that has. 0: 200. Then `step` only is how exact a value is written
    Maybe default_value{};          // What it starts with, or is put back to: reset()
    Says says{};                    // What to write in place of the number: {{0, "Sine"}, {1, "Saw"}}, or a function
    bool only_says = false;         // The number means nothing to a person, as it is only a place: nothing is written for a value that `says` has no words for
    bool passing = false;           // Of the moment, such as how far a song is, for others: who keeps how a page is leaves it out
    bool must_reach = false;        // A jump would do harm, as with a heater: a control in the hand has to reach the value first, that of others as well as `pickup`, whatever anybody has chosen for it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A slider that stands, with a cap to hold it by. Its marks have their words beside it
class Fader final : public Ranged {
public:
    Fader(lv_obj_t *parent, FaderOptions options);
    Box stop_box(int) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_MIN(theme().control_radius(theme().px(40)), theme().px(16)); }

private:
    struct Line {
        float value;
        std::string text;
        bool mark;
    };
    // What it takes many numbers written as text to know. A screen is drawn in parts, and each asks several times where the way is, so it is kept until it is measured again
    struct Sides {
        int left = 0, right = 0;        // From its left edge to the middle of the way, and from there on, if it is as wide as it likes
        std::vector<Line> lines{};
        float value = 0;                // That it was made for
    };
    const Sides &sides() const;
    std::vector<Line> lines() const;    // What stands beside it, without those that have no room
    int length() const;
    int left_side(const std::string &widest) const;
    int right_side(int left, const std::string &widest, const std::vector<Line> &lines) const;
    Box track() const;
    int above() const;                  // The value
    std::string shown_name() const { return _options.shows_label ? label() : std::string(); }
    void paint_pickup(Painter &p, const Box &box, int cap, int high) const;
    FaderOptions _options;
    mutable std::optional<Sides> _sides{};
    bool _dragged = false;
};
Ref<Fader> fader(lv_obj_t *parent, FaderOptions options);

struct RangeSliderOptions {
    std::string label{};
    std::string id{};
    float low = 25, high = 75, min = 0, max = 100, step = 1;
    std::string unit{};
    int width = FILL;
    std::function<void(float low, float high)> on_change{};
    Says low_says{}, high_says{};           // The app's own words for either end: {{40, "80 Hz"}}, or a function. With them no number is written for it, also where there are none for the value that it has now
    std::vector<DisabledPart> disabled_parts{};     // "low", "high"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// From one number to another. A press while it is held goes on to the second number.
class RangeSlider final : public Component {
public:
    RangeSlider(lv_obj_t *parent, RangeSliderOptions options);
    float low() const { return _options.low; }
    float high() const { return _options.high; }
    void set(float low, float high);
    void set_low_says(Says says);           // Before or after the value: words are for the one that they name
    void set_high_says(Says says);
    std::string words() const;              // Across from its label
    int stops() const override { return 1; }
    bool holds() const override { return can_use(0); }
    bool can_use(int) const override { return can(false) || can(true); }
    void turned(int steps) override;
    bool next_part() override;
    std::optional<PartMark> part_mark(const std::string &part) const override;
    void taken() override { _second = !can(false); }
    void describe(std::vector<Affordance> &to) const override;      // Two ranges: <id>-low and <id>-high
    const char *id_endings() const override { return "-low -high"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;
    void parts_changed() override;
    void relabeled() override { _options.label = label(); }
    bool part_is_off(int part) const override { return !can(part); }

private:
    Box track() const;
    bool can(bool second) const { return !off(second ? "high" : "low"); }
    std::optional<std::string> own_words(bool second) const;
    bool put(bool second, float value);         // False if it is there already
    RangeSliderOptions _options;
    Travel _way;
    bool _second = false;
};
Ref<RangeSlider> range_slider(lv_obj_t *parent, RangeSliderOptions options);

struct DialOptions {
    std::string label{};
    std::string id{};
    Maybe value = 0;            // Nothing: nobody knows it. It is no 0 then, and shows as --
    float min = 0, max = 100, step = 1;
    std::string unit{};
    const Icon *icon = nullptr;
    int size = 0;               // Across. 0: as large as the screen allows
    Tone tone = Tone::Primary;
    bool shows_label = true;        // Off: the label is only for others
    bool endless = false;       // It has no place of its own on the way: a knob with a ring of light around it, which shows the value
    bool lets_through = false;  // A finger that comes down beside its ring, in the middle of it or outside, isn't for it, but for what is behind: for who puts it into a scene of its own. The dial and others don't notice
    FillFrom fill = FillFrom::Zero;         // Where what is lit begins
    Maybe fill_from{};              // Or at this value, such as that of a mark
    bool sprung = false;            // It goes back to default_value, or else to 0, when a hand lets go of it: a pitch wheel
    Maybe pickup{};                 // Where the control in the hand stands, if that has no motor: Ranged::control_at()
    TakesHold takes_hold = TakesHold::Pickup;       // From when on that has the value. While nobody knows the value always at once
    std::function<void(float)> on_change{};
    std::vector<Mark> marks{};      // Values that matter, each on a step. They are drawn, and the dial stops on them: one more step goes on
    ValueScale scale{};             // ScaleKind::Log or Even, or points: {{0, -60}, {0.75, 0}, {1, 6}}, whose ends are min and max
    int steps = 0;                  // How many whole steps that has. 0: 200. Then `step` only is how exact a value is written
    Maybe default_value{};          // What it starts with, or is put back to: reset()
    Says says{};                    // What to write in place of the number: {{0, "Sine"}, {1, "Saw"}}, or a function
    bool only_says = false;         // The number means nothing to a person, as it is only a place: nothing is written for a value that `says` has no words for
    bool passing = false;           // Of the moment, such as how far a song is, for others: who keeps how a page is leaves it out
    bool must_reach = false;        // A jump would do harm, as with a heater: a control in the hand has to reach the value first, that of others as well as `pickup`, whatever anybody has chosen for it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// An arc around a large number. An endless one is a knob in a ring of light. The ring follows the value, whoever changes it. The knob only turns when a person turns it, however the value changes
// meanwhile, and a finger anywhere on it turns from the value that is there, so nothing jumps
class Dial final : public Ranged {
public:
    Dial(lv_obj_t *parent, DialOptions options);
    float place() const { return _place; }      // How far the knob of an endless one was turned, in degrees from the top, from 0 to 360
    void turned(int steps) override;

protected:
    bool goes_by_time() const override { return true; }
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_RADIUS_CIRCLE; }
    bool is_drawn(int x, int y) const override;
    void animated(const Tween &tween) override;

private:
    float at(int x, int y) const;       // How far on the way that is, or NAN beside the arc
    void paint_marks(Painter &p, int cx, int cy, float outer, bool with_words) const;
    std::string shown_name() const { return _options.shows_label ? label() : std::string(); }
    void paint_knob(Painter &p, int cx, int cy, int radius) const;
    int knob(int inner) const;
    DialOptions _options;
    float _drawn = 0;                   // On the way
    float _place = 0;                   // Of the knob
    float _from = NAN, _finger = 0;     // Where the finger was, in degrees, and how far on the way it has turned the value
    float _then = 0;                    // The value that this was for
};
Ref<Dial> dial(lv_obj_t *parent, DialOptions options);

struct NumberOptions {
    std::string label{};
    std::string id{};
    Maybe value = 0;                // Nothing: nobody knows it. It is no 0 then, and shows as --
    float min = 0, max = 99, step = 1;
    std::string unit{};
    int width = NATURAL;
    std::function<void(float)> on_change{};
    std::vector<Mark> marks{};      // Values that matter, each on a step. They are drawn, and the dial stops on them: one more step goes on
    ValueScale scale{};             // ScaleKind::Log or Even, or points: {{0, -60}, {0.75, 0}, {1, 6}}, whose ends are min and max
    int steps = 0;                  // How many whole steps that has. 0: 200. Then `step` only is how exact a value is written
    Maybe default_value{};          // What it starts with, or is put back to: reset()
    Says says{};                    // What to write in place of the number: {{0, "Sine"}, {1, "Saw"}}, or a function
    bool only_says = false;         // The number means nothing to a person, as it is only a place: nothing is written for a value that `says` has no words for
    bool passing = false;           // Of the moment, such as how far a song is, for others: who keeps how a page is leaves it out
    bool must_reach = false;        // A jump would do harm, as with a heater: a control in the hand has to reach the value first, that of others as well as `pickup`, whatever anybody has chosen for it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A number between a minus and a plus
class Number final : public Ranged {
public:
    Number(lv_obj_t *parent, NumberOptions options);

protected:
    bool goes_by_time() const override { return true; }
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;

private:
    int middle() const;                 // How wide what is between the two is
};
Ref<Number> number(lv_obj_t *parent, NumberOptions options);

struct RatingOptions {
    std::string label{};
    std::string id{};
    int value = 0, max = 5;
    const Icon *icon = nullptr;     // A star if left out
    std::function<void(int)> on_change{};
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Rating final : public Ranged {
public:
    Rating(lv_obj_t *parent, RatingOptions options);
    int value() const { return static_cast<int>(Ranged::value()); }     // Whole ones only
    void on_change(std::function<void(int)> told);
    void describe(std::vector<Affordance> &to) const override;

protected:
    bool goes_by_time() const override { return true; }
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;

private:
    const Icon *_icon;
};
Ref<Rating> rating(lv_obj_t *parent, RatingOptions options);

// --- To look at ---------------------------------------------------------------------------------------------------

// Something that shows how far along things are
class Showing : public Component {
public:
    void set(float value);          // 0 to 1
    float value() const { return _at.target(); }

protected:
    Showing(lv_obj_t *parent, std::string label, float value) : Component(parent, {}, std::move(label)), _at(*this, within(0, value, 1, 0)) {}
    int reach() const override { return 0; }
    float at() const { return _at.now(); }

private:
    Tween _at;
};

struct ProgressOptions {
    std::string label{};            // Above the bar, with the percentage
    float value = 0;                // 0 to 1
    Tone tone = Tone::Primary;
    int width = FILL;
};

class Progress final : public Showing {
public:
    Progress(lv_obj_t *parent, ProgressOptions options);
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;

private:
    Tone _tone;
};
Ref<Progress> progress(lv_obj_t *parent, ProgressOptions options);

struct ProgressRingOptions {
    float value = 0;                // 0 to 1
    std::string text{};             // In the middle. Left out: the percentage
    Tone tone = Tone::Primary;
    int size = 0;
};

class ProgressRing final : public Showing {
public:
    ProgressRing(lv_obj_t *parent, ProgressRingOptions options);
    void set_text(std::string text);
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;

private:
    ProgressRingOptions _options;
};
Ref<ProgressRing> progress_ring(lv_obj_t *parent, ProgressRingOptions options);

struct Band {
    float to;                       // From the band before it up to here
    Tone tone;
};

struct GaugeOptions {
    std::string label{};
    float value = 0, min = 0, max = 100, step = 1;
    std::string unit{};
    std::vector<Band> bands{};      // Colours along the scale
    int size = 0;
};

// A measurement on a scale, with a needle
class Gauge final : public Component {
public:
    Gauge(lv_obj_t *parent, GaugeOptions options);
    void set(float value);                  // What isn't a number isn't known: two hyphens, and no needle
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    GaugeOptions _options;
    Tween _at;
};
Ref<Gauge> gauge(lv_obj_t *parent, GaugeOptions options);

// Things that move while they are there: a timer that stops when they are hidden
class Moving : public Component {
protected:
    Moving(lv_obj_t *parent, uint32_t period, std::string id = {});
    ~Moving() override;
    virtual void step() = 0;

private:
    lv_timer_t *_timer;
};

class Spinner final : public Moving {
public:
    Spinner(lv_obj_t *parent, Size size) : Moving(parent, 40), _size(size) {}

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void step() override;
    int reach() const override { return 0; }

private:
    Size _size;
    float _turn = 0;
};
Ref<Spinner> spinner(lv_obj_t *parent, Size size = Size::Medium);

enum class SkeletonShape : uint8_t { Line, Circle, Box };

// Where something will be once it was loaded
class Skeleton final : public Moving {
public:
    Skeleton(lv_obj_t *parent, SkeletonShape shape, int width, int height);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void step() override;
    int reach() const override { return 0; }

private:
    SkeletonShape _shape;
    int _high;
    int _phase = 0;
};
Ref<Skeleton> skeleton(lv_obj_t *parent, SkeletonShape shape, int width = FILL, int height = 0);

enum class Trend : uint8_t { None, Up, Down };

struct StatOptions {
    std::string label{};
    std::string value{};
    std::string unit{};
    std::string change{};           // Such as "+4%"
    Tone change_tone = Tone::Success;
    Trend trend = Trend::None;      // An arrow before the change, so that its colour isn't all that says it
    const Icon *icon = nullptr;
    int width = NATURAL;
};

class Stat final : public Component {
public:
    Stat(lv_obj_t *parent, StatOptions options);
    void set(std::string value, std::string change = {}, Tone change_tone = Tone::Success);
    void set_trend(Trend trend);
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    StatOptions _options;
};
Ref<Stat> stat(lv_obj_t *parent, StatOptions options);

// "12 points, from 3 to 41, last 38, 2 not known", or that there is nothing yet, or that nobody knew any
std::string said_of(const std::vector<float> &values, float step, const std::string &unit);

struct SparklineOptions {
    std::string label{};            // For who doesn't see it. Not drawn
    std::vector<float> values{};    // The oldest first. What isn't a number is a hole: nobody knew it then
    int marked = -1;                // The one with the mark. -1: the last
    float step = 1;                 // How exact values are said
    Maybe least_step{};             // The values' own smallest step, such as 0.1 for 21.5: then its height is never less than ten of these, and what hardly changes looks so. Left out: it always fills its height
    std::string unit{};
    bool bars = false;
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;
};

// A few values over time, without a scale. One of them is marked, the last if nothing else is said. The line is never drawn through a hole, and a value alone between two is a dot
class Sparkline final : public Component {
public:
    Sparkline(lv_obj_t *parent, SparklineOptions options);
    void set(std::vector<float> values);
    void push(float value);         // The oldest one goes
    void mark(int index);
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    SparklineOptions _options;
};
Ref<Sparkline> sparkline(lv_obj_t *parent, SparklineOptions options);

struct ReadingOptions {
    std::string label{};
    std::string id{};
    Maybe value{};                  // Nothing: nobody knows it, and it shows as --
    std::string text{};             // In place of the number, such as "Open"
    float step = 1;                 // How exact the number is written, and told
    std::string unit{};
    std::vector<float> past{};      // How it came there: a small line beside it, the oldest first. What isn't a number is a hole
    Maybe least_step{};             // Of that line, as with a sparkline
    Tone tone = Tone::Primary;      // Of that line
    int width = FILL;
};

// A value that somebody else says, with its name and maybe its past. To others it is a reading: nobody can set it, and the dial doesn't stop at it. Its past is only shown, and said to who doesn't see it
class Reading final : public Component {
public:
    Reading(lv_obj_t *parent, ReadingOptions options);
    void set(Maybe value);                  // Another number, or that nobody knows it. In place of a text, too
    void set_text(std::string text);        // Another text. An empty one: nobody knows it
    void set_past(std::vector<float> past);
    Maybe value() const { return _options.value; }
    bool known() const { return !_options.text.empty() || _options.value; }
    std::string text() const;               // As it is written, with its unit
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;     // "Room: 21.5°C, lately from 19.0 to 21.5°C"

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    int line() const;                       // How wide its past is
    bool below(int width) const;            // That has no room beside the words
    ReadingOptions _options;
};
Ref<Reading> reading(lv_obj_t *parent, ReadingOptions options);

} // namespace arx
