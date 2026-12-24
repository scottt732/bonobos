#pragma once

#include "core.hpp"

// Playing music
namespace kit {

struct TransportOptions {
    std::string id = "player";
    bool playing = false;
    std::function<void()> on_previous{}, on_next{}; // A button is only there if it does something
    std::function<void(bool playing)> on_play{};
};

class Transport final : public Component {
public:
    Transport(lv_obj_t *parent, TransportOptions options);
    void set_playing(bool playing);
    bool playing() const { return _options.playing; }
    int stops() const override { return 1 + (_options.on_previous ? 1 : 0) + (_options.on_next ? 1 : 0); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override { return theme().control_radius(stop_box(stop).h); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int role(int stop) const { return stop + (_options.on_previous ? 0 : 1); }      // 0 previous, 1 play, 2 next
    TransportOptions _options;
};
Ref<Transport> transport(lv_obj_t *parent, TransportOptions options);

struct NowPlayingOptions {
    std::string title{}, artist{};
    const lv_image_dsc_t *picture = nullptr;        // Has to stay where it is
    float seconds = 0, at = 0;                      // 0 seconds: no position, such as for radio
    std::function<void(float at)> on_seek{};        // Left out: the position is only shown
    TransportOptions transport{};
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
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void put(float at);
    float start() const;
    float there(int x, int y) const;                // The position at a point of the ring, or -1 beside it
    NowPlayingOptions _options;
    Ref<Transport> _buttons;
};
Ref<NowPlaying> now_playing(lv_obj_t *parent, NowPlayingOptions options);
std::string clock_text(float seconds);              // 3:05

} // namespace kit
