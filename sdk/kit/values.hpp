#pragma once

#include "core.hpp"

// Numbers: to set, and to look at
namespace kit {

// A number between two others. The dial changes it once it is held.
class Ranged : public Component {
public:
    float value() const { return _value; }
    float shown() const { return _shown.now(); }        // On its way to value()
    float min() const { return _min; }
    float max() const { return _max; }
    void set_value(float value);                        // Doesn't call back
    void set_range(float min, float max, float step);
    void nudge(int steps);                              // As if someone turned
    void on_change(std::function<void(float)> told) { _on_change = std::move(told); }
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Ranged(lv_obj_t *parent, std::string id, std::string label, float value, float min, float max, float step, std::string unit,
           std::function<void(float)> on_change);
    Result perform(const std::string &id, const Operation &operation) override;
    void put(float value, bool glide);                  // From a finger or the dial: calls back if it is another one
    float fraction(float value) const { return _max > _min ? (value - _min) / (_max - _min) : 0; }
    std::string words(float value) const { return number_text(value, _step, _unit); }
    std::string widest() const;

private:
    float fit(float value) const;

    std::function<void(float)> _on_change;
    float _value, _min, _max, _step;
    std::string _unit;
    Tween _shown;
    uint32_t _turned = 0;
    bool _up = true;
};

struct SliderOptions {
    std::string label{};        // Above the track, with the value. Left out: only the track
    std::string id{};
    float value = 0, min = 0, max = 100, step = 1;
    std::string unit{};
    const Icon *icon = nullptr;
    int width = FILL;
    std::function<void(float)> on_change{};
};

class Slider final : public Ranged {
public:
    Slider(lv_obj_t *parent, SliderOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;

private:
    Box track() const;
    const Icon *_icon;
    bool _bare;
};
Ref<Slider> slider(lv_obj_t *parent, SliderOptions options);

struct RangeSliderOptions {
    std::string label{};
    std::string id{};
    float low = 25, high = 75, min = 0, max = 100, step = 1;
    std::string unit{};
    int width = FILL;
    std::function<void(float low, float high)> on_change{};
};

// From one number to another. A press while it is held goes on to the second number.
class RangeSlider final : public Component {
public:
    RangeSlider(lv_obj_t *parent, RangeSliderOptions options);
    float low() const { return _options.low; }
    float high() const { return _options.high; }
    void set(float low, float high);
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    bool next_part() override;
    void stop_reached(int) override { _second = false; }
    void describe(std::vector<Affordance> &to) const override;      // Two ranges: <id>-low and <id>-high

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    Box track() const;
    void put(bool second, float value);
    RangeSliderOptions _options;
    bool _second = false;
};
Ref<RangeSlider> range_slider(lv_obj_t *parent, RangeSliderOptions options);

struct DialOptions {
    std::string label{};
    std::string id{};
    float value = 0, min = 0, max = 100, step = 1;
    std::string unit{};
    const Icon *icon = nullptr;
    int size = 0;               // Across. 0: as large as the screen allows
    Tone tone = Tone::Primary;
    std::function<void(float)> on_change{};
};

// An arc around a large number
class Dial final : public Ranged {
public:
    Dial(lv_obj_t *parent, DialOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_RADIUS_CIRCLE; }
    void animated(const Tween &tween) override;

private:
    float at(int x, int y) const;       // The value there, or NAN beside the arc
    DialOptions _options;
    float _drawn = 0;
};
Ref<Dial> dial(lv_obj_t *parent, DialOptions options);

struct NumberOptions {
    std::string label{};
    std::string id{};
    float value = 0, min = 0, max = 99, step = 1;
    std::string unit{};
    int width = NATURAL;
    std::function<void(float)> on_change{};
};

// A number between a minus and a plus
class Number final : public Ranged {
public:
    Number(lv_obj_t *parent, NumberOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;
};
Ref<Number> number(lv_obj_t *parent, NumberOptions options);

struct RatingOptions {
    std::string label{};
    std::string id{};
    int value = 0, max = 5;
    const Icon *icon = nullptr;     // A star if left out
    std::function<void(float)> on_change{};
};

class Rating final : public Ranged {
public:
    Rating(lv_obj_t *parent, RatingOptions options);

protected:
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
    Showing(lv_obj_t *parent, std::string label, float value) : Component(parent, {}, std::move(label)), _at(*this, value) {}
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
    void set(float value);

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
    Moving(lv_obj_t *parent, uint32_t period);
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

struct StatOptions {
    std::string label{};
    std::string value{};
    std::string unit{};
    std::string change{};           // Such as "+4%"
    Tone change_tone = Tone::Success;
    const Icon *icon = nullptr;
    int width = NATURAL;
};

class Stat final : public Component {
public:
    Stat(lv_obj_t *parent, StatOptions options);
    void set(std::string value, std::string change = {}, Tone change_tone = Tone::Success);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    StatOptions _options;
};
Ref<Stat> stat(lv_obj_t *parent, StatOptions options);

struct SparklineOptions {
    std::vector<float> values{};
    bool bars = false;
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;
};

// A few values over time, without a scale. The last one is marked.
class Sparkline final : public Component {
public:
    Sparkline(lv_obj_t *parent, SparklineOptions options);
    void set(std::vector<float> values);
    void push(float value);         // The oldest one goes

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    SparklineOptions _options;
};
Ref<Sparkline> sparkline(lv_obj_t *parent, SparklineOptions options);

} // namespace kit
