#pragma once

#include "parts.hpp"
#include "waves.hpp"

// How a sound is shaped, and what it looks like. waves.hpp has what needs no screen
namespace arx {

struct EnvelopeOptions {
    std::string label{};
    std::string id{};                           // "envelope" without a label
    std::vector<EnvelopeStage> stages{};        // From the first on: envelopes::adsr() and others. Left out: an attack, a decay, a sustain and a release
    float shortest = 1, longest = 10000;        // ms. Between these ten times as long is as far everywhere
    int steps = 200;                            // Of a time
    std::vector<Mark> marks{};                  // Times that matter
    bool curves = false;                        // How each stage bends can be set, too
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // Of the picture. 0: 150 pixels on a 466 pixel screen
    std::function<void(const std::string &stage, const std::string &part, float value)> on_change{};      // "time" in ms, "place" or "level" from 0 to 1, or "curve"
    std::vector<DisabledPart> disabled_parts{};         // "attack", "attack-level", "attack-curve"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A shape with something to take hold of at each stage. The dial goes from one to the next. A press holds it, and turning changes its time; if it has a level of its own, too, the next press goes on to that. A finger drags it: to the side for the time, and up
// and down for the level. To others each stage is a range, <id>-attack, in ms, or a level from 0 to 1
class Envelope final : public Parted {
public:
    Envelope(lv_obj_t *parent, EnvelopeOptions options);
    const std::vector<EnvelopeStage> &stages() const { return _options.stages; }
    void set_stages(std::vector<EnvelopeStage> stages);         // Doesn't call back. The dial stays on its stage, by the id
    bool set(const std::string &stage, Maybe time, Maybe level);        // Of one, and what isn't said stays. `time` is the place of a stage that says that. False if there is none with that id
    void set_time_says(const std::string &stage, Says says);    // Other words for its time, or its place. Before or after the value: they are for the one that they name
    void set_level_says(const std::string &stage, Says says);
    void reset();                                               // All that has a default goes back to it, as if a person did it
    Box stop_box(int stop) const override;
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override { return stop_box(stop).h / 2; }
    void part_changed(int part) override;
    std::string part_says(int part, float value) const override;

private:
    struct Meant {
        size_t stage;
        char what;                              // t, p, l or c: its time, its place, its level or its curve
    };
    void build();
    Travel times() const { return Travel(_options.shortest, _options.longest, 0.1f, ScaleKind::Log, _options.steps, _options.marks); }
    std::string name(size_t stage) const;       // The kit's word, or what its `label` says
    std::string heard_of(size_t stage) const { return heard_name(_options.stages[stage].id, name(stage)); }
    std::string label_of(int part) const;       // What others call it
    void parts_renamed() override;
    int part_of(size_t stage, char what) const; // -1 if that can't be set
    static std::optional<float> &value_of(EnvelopeStage &stage, char what);
    void set_words(const std::string &stage, bool time, Says says);
    bool stage_can(size_t stage) const;         // Whether anything of it can be changed. One that has nothing is as it always was
    int level_part(size_t stage) const;         // What sets where it ends: its own level, or that of the stage it goes to
    Box picture() const;
    lv_point_t grip(size_t stage) const;
    size_t stage_at(int stop) const { return _meant[static_cast<size_t>(first_in(stop))].stage; }
    int nearest(int x, int y) const;            // Stop
    EnvelopeOptions _options;
    std::vector<Meant> _meant;                  // What each part is
    int _grabbed = -1;
};
Ref<Envelope> envelope(lv_obj_t *parent, EnvelopeOptions options);
std::string time_text(float ms);                // "8.5 ms", "250 ms", "1.25 s"
std::string place_text(float share, int steps);         // "45%", and with more than 100 steps "44.5%"

struct WaveformOptions {
    std::string label{};
    std::string id{};                           // "waveform" without a label
    std::vector<float> samples{};               // From -1 to 1. As many as there are
    WaveShape shape = WaveShape::None;          // Or one of these, for an oscillator or an LFO
    float turns = 1;                            // How many of them show
    float length = 100;                         // How long all of it is, in `unit`: its marks go from 0 to this
    float step = 1;
    std::string unit = "%";
    Maybe start{}, end{}, loop_from{}, loop_to{};       // Marks that can be moved, each only there if it is said
    Maybe playhead{};                           // Where it is now, as the app says
    float zoom = 1;                             // How many times closer
    float view = 0;                             // Where what shows begins, in `unit`
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // Of the picture. 0: 150
    std::function<void(const std::string &mark, float value)> on_change{};        // "start", "end", "loop_from" or "loop_to"
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A sound, or one turn of an oscillator. The lowest and the highest of each column show, so no peak is lost. Its marks are ranges to others, <id>-start, <id>-loop-from, <id>-loop-to and <id>-end, and none goes past another. With more zoom what a hand holds stays in view
class Waveform final : public Parted {
public:
    Waveform(lv_obj_t *parent, WaveformOptions options);
    void set_samples(std::vector<float> samples);
    void set_shape(WaveShape shape);
    void set_playhead(Maybe at);
    void set_view(float zoom, float view);
    bool set_mark(const std::string &mark, float value);        // False if it has none of that name. Doesn't call back
    Maybe mark(const std::string &mark) const;
    float zoom() const { return _options.zoom; }
    float view() const;                         // Where what shows begins now
    Box stop_box(int stop) const override;
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().metrics.tiny ? 0 : theme().px(8); }
    void part_changed(int part) override;
    float kept(int part, float value) const override;

private:
    Box picture() const;
    int x_of(float value) const;
    int nearest(int x) const;
    WaveformOptions _options;
    void settle();
    std::vector<std::string> _marks;            // Which each part is
    std::vector<float> _said;                   // Where the app, or a person, put each
    int _grabbed = -1;
};
Ref<Waveform> waveform(lv_obj_t *parent, WaveformOptions options);

struct ScopeOptions {
    std::string label{};
    std::vector<float> samples{};               // What there is to see right now. It keeps nothing of what was before
    float min = -1, max = 1;                    // Below and above that it is at the edge
    Maybe trigger{};                            // It begins where it rises through this, so that the picture stands still
    float step = 0.01f;                         // How exact values are said
    std::string unit{};
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // 0: 150
};

// What a signal looks like right now
class Scope final : public Component {
public:
    Scope(lv_obj_t *parent, ScopeOptions options);
    void set(std::vector<float> samples);
    std::string reads() const override;         // "Out: from -0.6 to 0.8"

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    ScopeOptions _options;
};
Ref<Scope> scope(lv_obj_t *parent, ScopeOptions options);

struct SpectrumOptions {
    std::string label{};
    std::vector<float> levels{};                // In dB, from the lowest frequency to the highest
    std::vector<float> peaks{};                 // As many, held as long as the app likes: a thin line
    float low = 20, high = 20000;               // Hz, of the first and of the last
    bool even = false;                          // They are as many Hz from each other, as of a Fourier transform. Otherwise as many times. It is drawn the second way in any case
    float min = -90, max = 0, step = 1;         // dB
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                             // 0: 150
};

// How loud each frequency is right now
class Spectrum final : public Component {
public:
    Spectrum(lv_obj_t *parent, SpectrumOptions options);
    void set(std::vector<float> levels, std::vector<float> peaks = {});
    std::string reads() const override;         // "Out: highest -12 dB at 440 Hz"

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    SpectrumOptions _options;
};
Ref<Spectrum> spectrum(lv_obj_t *parent, SpectrumOptions options);
std::string hz_text(float hz);                  // "440 Hz", "1.2 kHz"

} // namespace arx
