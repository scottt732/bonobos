#pragma once

#include "charts.hpp"
#include "parts.hpp"
#include "values.hpp"

// Levels of sound, and what they are set with. media.hpp has the transport
namespace arx {

ValueScale level_scale(float min = -60, float max = 6);         // As a mixer has it: more room near 0 dB than far below. With other ends it goes straight between those of its points that are within them
std::vector<Band> level_bands();                                // Up to -12 dB it is fine, up to -3 it is loud, and above that too loud. The kit's own

struct StereoMeterOptions {
    std::string label{};
    std::string id{};                           // "meter" without a label
    Maybe left{}, right{};                      // How loud it is now. Without `right` there is one bar. Both left out: nothing is known
    Maybe peak_left{}, peak_right{};            // The highest of late, held as long as the app likes: it keeps nothing
    bool clip_left = false, clip_right = false; // It was too loud, until the app says otherwise
    float min = -60, max = 6, step = 1;
    std::string unit = "dB";
    ValueScale scale{};                         // Left out: level_scale() with these ends
    std::vector<Band> bands{};                  // Left out: level_bands()
    bool hangs = false;                         // From the highest value down: how much a compressor takes away. Then its colour is `tone`
    Tone tone = Tone::Warning;
    bool upright = false;
    bool ruler = true;                          // Numbers beside it
    Maybe correlation{};                        // From -1, where both sides cancel each other, to 1, where they are the same
    int length = 0;                             // Upright: how high its bars are. 0: 240 pixels on a 466 pixel screen
    int width = FILL;                           // Upright: as wide as it is
    std::function<void()> on_clear{};           // Adds a button that puts the marks for too loud out. The app does it
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// How loud both sides are. To others it is nothing but the button, <id>-clear, if there is one
class StereoMeter final : public Component {
public:
    StereoMeter(lv_obj_t *parent, StereoMeterOptions options);
    void set(Maybe left, Maybe right, Maybe peak_left = {}, Maybe peak_right = {});
    void set_clip(bool left, bool right);
    void set_correlation(Maybe correlation);
    int stops() const override { return _options.on_clear ? 1 : 0; }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return "-clear"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int sides() const { return _options.right || (!_options.left && !_options.right) ? 2 : 1; }
    float share(float value) const { return _way.share(value); }
    Box bar(int side) const;
    Box lamp(int side) const;
    int top() const;
    Tone tone_at(float value) const;
    StereoMeterOptions _options;
    Travel _way;
};
Ref<StereoMeter> stereo_meter(lv_obj_t *parent, StereoMeterOptions options);

struct MixerStripOptions {
    std::string label{};                        // Above it
    std::string id{};                           // "strip" without a label
    Maybe level = 0;                            // dB. Nothing: nobody knows it
    TakesHold takes_hold = TakesHold::Pickup;   // From when on a fader in the hand has the level: control_at()
    bool must_reach = false;                    // A jump would do harm: every control has to reach the level first, whatever anybody has chosen for it
    float min = -60, max = 6;                   // dB
    std::optional<std::string> level_unit{};    // Written and told as it is given, such as "dBFS". Left out: dB. The scale stays that of dB; for what isn't there are `level_steps` and words
    int level_steps = 0;                        // More than 0: the level is no dB, but a place on an even way from `min` to `max` with so many whole steps. Then it has no mark, no unit and nothing to be put back to
    float pan = 0;                              // From -50, all to the left, to 50
    float pan_min = -50, pan_max = 50, pan_step = 1;            // Or between these, and as exact as that is
    float pan_middle = 0;                       // Written as C. The dial stops there, what is lit begins there, and it is put back to that
    bool mute = false, solo = false, arm = false;
    Maybe left{}, right{}, peak_left{}, peak_right{};           // As stereo_meter has them. Without any there is no meter
    bool clip_left = false, clip_right = false;
    Tone tone = Tone::Primary;
    int length = 0;                             // Of the way of its fader. 0: 180 pixels on a 466 pixel screen
    std::function<void(float level)> on_level{};
    std::function<void(float pan)> on_pan{};    // Each of these is only there if it does something
    std::function<void(bool on)> on_mute{}, on_solo{}, on_arm{};
    Says level_says{}, pan_says{};              // The app's own words for each: {{-12, "-12.0 dB"}}, or a function. With them no number is written for it, also where there are none for the value that it has now
    std::vector<DisabledPart> disabled_parts{};         // "level", "pan", "mute", "solo", "arm"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One channel of a mixer. Several in a row are the mixer. Its parts keep ids of their own: <id>-level, <id>-pan, <id>-mute, <id>-solo and <id>-arm, and each is a place for the dial, from above
class MixerStrip final : public Component {
public:
    MixerStrip(lv_obj_t *parent, MixerStripOptions options);
    float level() const { return !known() ? _options.min : _level ? _level->value() : *_options.level; }       // The lowest one while nobody knows it
    bool known() const { return _level ? _level->known() : _options.level.has_value(); }
    float pan() const { return _pan ? _pan->value() : _options.pan; }
    bool mute() const { return _options.mute; }
    bool solo() const { return _options.solo; }
    bool arm() const { return _options.arm; }
    void set_level(float level);                // None of these calls back
    void set_unknown();                         // Nobody knows the level any more
    void set_pan(float pan);
    void set_mute(bool on);
    void set_solo(bool on);
    void set_arm(bool on);
    void set_meter(Maybe left, Maybe right, Maybe peak_left = {}, Maybe peak_right = {});
    void set_clip(bool left, bool right);
    void control_at(Maybe level) { _level->control_at(level); }         // Where the fader in the hand stands: Ranged::control_at()
    TakesHold takes_hold() const { return _options.takes_hold; }
    void set_takes_hold(TakesHold how);
    void set_must_reach(bool must);
    void set_level_says(Says says);             // Before or after the value: words are for the one that they name
    void set_pan_says(Says says);
    bool together() const override { return true; }
    std::optional<PartMark> part_mark(const std::string &part) const override;
    std::string reads() const override;
    const char *id_endings() const override { return "-pan -mute -solo -arm -level -meter"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void restyled() override;
    void enabled_changed() override;
    void parts_changed() override { enabled_changed(); }
    void parts_renamed() override;
    int reach() const override { return marked_part().empty() ? 0 : Component::reach(); }        // Its parts draw their own marks, but not the one that somebody else gives

private:
    std::string pan_text(float value) const;
    std::string label_of(const char *part) const;       // What others call it: "pan"
    std::string level_unit() const { return _options.level_unit.value_or("dB"); }
    Says own_or_kits(const Says &own, bool pan) const;
    MixerStripOptions _options;
    Ref<Fader> _level;
    Ref<Dial> _pan;
    Ref<Toggling> _mute, _solo, _arm;
    Ref<StereoMeter> _meter;
};
Ref<MixerStrip> mixer_strip(lv_obj_t *parent, MixerStripOptions options);

} // namespace arx
