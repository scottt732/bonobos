#pragma once

#include "controls.hpp"
#include "music.hpp"
#include "parts.hpp"
#include "when.hpp"

// Playing music
namespace arx {

struct TransportOptions {
    std::string id = "player";
    bool playing = false;
    std::function<void()> on_previous{}, on_next{}; // A button is only there if it does something
    std::function<void(bool playing)> on_play{};
    // What a sequencer has besides. Each is only there if it is given
    std::function<void()> on_stop{};
    bool record = false, loop = false, metronome = false;
    std::function<void(bool on)> on_record{}, on_loop{}, on_metronome{};
    Maybe tempo{};                                  // Quarters in a minute
    float slowest = 20, fastest = 300, tempo_step = 1;      // Not below 1, unless the app has its own words for it
    std::function<void(float tempo)> on_tempo{};    // Without it the tempo only shows
    std::optional<std::string> tempo_unit{};        // Written and told as it is given, such as "BPM", or nothing for "". Left out: the kit's own word. It is quarters in a minute in any case; for what isn't there are words
    Says tempo_says{};                              // The app's own words for it: {{60, "120.0"}}, or a function. The number is the app's own then: it has no unit, and how long it took to come to the position isn't worked out from it
    Clock clock{};                                  // Milliseconds from wherever it likes. With it there is a button to tap the tempo. Or call tap()
    std::optional<int> position{};                  // In ticks, as the app says: bars, beats and ticks, and the time that takes with this tempo
    int resolution = 480;                           // Ticks in a quarter: musical::RESOLUTION
    int beats = 4, beat_unit = 4;                   // 6 and 8 for 6/8
    std::optional<int> loop_from{}, loop_to{};      // In ticks: both, or none. They go from beat to beat
    int length = 0;                                 // In ticks: no loop ends after it. 0: 256 bars
    std::function<void(int from, int to)> on_loop_ends{};       // Without it they only show
    std::vector<DisabledPart> disabled_parts{};     // "previous", "play", "next", "stop", "record", "loop", "metronome", "tempo", "loop-from", "loop-to"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Previous, play and next, and what a sequencer has. It keeps no time: where it is and how long that took are what the app says
class Transport final : public Parted {
public:
    Transport(lv_obj_t *parent, TransportOptions options);
    void set_playing(bool playing);
    bool playing() const { return _options.playing; }
    void set_record(bool on);                       // None of these calls back
    void set_loop(bool on);
    void set_metronome(bool on);
    void set_tempo(float tempo);
    void set_tempo_says(Says says);                 // Before or after the tempo: words are for the one that they name
    Maybe tempo() const { return _options.tempo; }
    void set_position(std::optional<int> ticks);
    void set_loop_ends(int from, int to);
    void tap(int64_t ms);                           // Somebody tapped the tempo at this moment. From the second tap on it is what comes of them, as if a person set it
    Box stop_box(int stop) const override;
    bool can_use(int stop) const override;
    std::string reads() const override;             // Where it is and how fast. Nothing if it has only buttons
    const char *id_endings() const override { return _all_endings.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    void tapped(int x, int y) override;
    void part_changed(int part) override;
    void part_pressed(int part) override;
    float kept(int part, float value) const override;
    std::string part_says(int part, float value) const override;

private:
    enum Role : uint8_t { Previous, Play, Next, Stop, Record, Loop, Metronome, Tempo, Tap, LoopFrom, LoopTo };
    int part_for(Role role) const;                  // -1 if it isn't there
    std::string label_of(Role role) const;          // What others call it
    void parts_renamed() override;
    void say(Role role, bool &is, bool on);
    musical::Signature signature() const { return {_options.beats, _options.beat_unit}; }
    std::string place_text(int ticks, bool all) const;      // "3.2.120"
    bool in_bpm() const { return _options.tempo && !_options.tempo_says.given(); }
    float slowest() const;
    std::string tempo_unit() const;                 // None where the app has words, as it is in those
    float kept_tempo(float tempo) const;
    Travel tempo_way() const;
    std::string tempo_text() const;                 // Empty if the app has words, and none for this one
    int main_width() const;
    int row_top(int row) const;                     // Of the position, the large buttons, the small ones, the tempo, and the ends of the loop
    std::vector<int> in_row(int row) const;         // Parts
    bool has_row(int row) const;
    TransportOptions _options;
    std::vector<Role> _roles;                       // Of each part
    std::string _all_endings;
    musical::Taps _taps;
};
Ref<Transport> transport(lv_obj_t *parent, TransportOptions options);

struct NowPlayingOptions {
    std::string title{}, artist{};
    const lv_image_dsc_t *picture = nullptr;        // Has to stay where it is
    float seconds = 0, at = 0;                      // 0 seconds: no position, such as for radio
    std::function<void(float at)> on_seek{};        // Left out: the position is only shown
    TransportOptions transport{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A whole screen: the picture, what is playing, the buttons, and the position around the edge
class NowPlaying final : public Component {
public:
    NowPlaying(lv_obj_t *parent, NowPlayingOptions options);
    void set_track(std::string title, std::string artist, float seconds, const lv_image_dsc_t *picture = nullptr);
    void set_at(float at);
    void set_playing(bool playing);
    int stops() const override { return _options.on_seek && _options.seconds > 0 ? 1 : 0; }
    Box stop_box(int) const override;
    bool holds() const override { return true; }
    void turned(int steps) override;                // Five seconds each
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;
    int reach() const override { return 0; }
    void enabled_changed() override;                // Its buttons are part of it
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void put(float at);
    void place(float at);
    float start() const;
    float there(int x, int y) const;                // The position at a point of the ring, or -1 beside it
    NowPlayingOptions _options;
    Ref<Transport> _buttons;
};
Ref<NowPlaying> now_playing(lv_obj_t *parent, NowPlayingOptions options);
std::string clock_text(float seconds);              // 3:05

} // namespace arx
