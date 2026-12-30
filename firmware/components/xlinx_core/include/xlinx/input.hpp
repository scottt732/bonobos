// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/input.hpp
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "xlinx/model.hpp"

namespace xlinx {

// Six lowercase hex digits; call with esp_random() once per start
std::string make_boot_id(uint32_t random);

// Numbers every input of this boot, from 1
class InputCounter {
public:
    explicit InputCounter(std::string boot) : _boot(std::move(boot)) {}
    const std::string &boot() const { return _boot; }
    uint32_t next() { return ++_n; }
    uint32_t last() const { return _n; }

private:
    std::string _boot;
    uint32_t _n = 0;
};

// Dial steps that arrive within 40 ms go out as one input
class StepMerger {
public:
    static constexpr uint32_t WINDOW_MS = 40;
    void add(int steps, uint32_t now_ms);
    std::optional<int> take(uint32_t now_ms);
    // What is waiting, without waiting longer
    std::optional<int> flush();

private:
    int _pending = 0;
    uint32_t _since = 0;
    bool _open = false;
};

// Where a finger has put the ranges that a screen draws. Of each, only the newest place within 40 ms goes out.
class Drags {
public:
    struct Drag {
        std::string range;
        std::string view;               // The one that the finger was put on
        double share = 0;
        uint32_t since = 0;
    };
    // Whether it waits from another view. Then all of it goes out before a new place: two views are never one input
    bool has_other(const std::string &range, const std::string &view) const;
    void put(const std::string &range, const std::string &view, double share, uint32_t now_ms);
    // Those that are due, or all without a time, in the order they were begun
    std::vector<Drag> take(std::optional<uint32_t> now_ms);
    void clear() { _waiting.clear(); }

private:
    std::vector<Drag> _waiting;
};

// How far a turn goes in a wide range, such as the time of a long video: step by step when turned slowly, and
// up to what the engine allows per detent when turned fast.
class Pace {
public:
    static constexpr uint32_t SLOW_MS = 120, FAST_MS = 25;     // Between two detents
    // detents: as turned. most: the steps of one, at most.
    int steps(int detents, double most, uint32_t now_ms);

private:
    int _way = 0;
    uint32_t _at = 0;
    double _gap = SLOW_MS;
};

// What the knob shows: the scene's selection or value, moved by its own turns the app hasn't applied yet. Each
// message stops at the ends by itself, as the engine will do it: at the end of a list, 5 further and then 2 back
// shows 2 back. What wasn't sent yet counts as one message.
class Selection {
public:
    // Longer than an answer takes over poor Wi-Fi: giving up on turns that do count makes a list jump back and forth
    static constexpr uint32_t DISCARD_MS = 3000;
    void sent(uint32_t n, int delta, uint32_t now_ms);
    // A finger has put the value there. Not sent yet: renumber() says when it is
    void placed(double to, uint32_t now_ms);
    // A different or missing boot id acknowledges nothing
    void scene(int selected_index, const std::optional<Mark> &ack, const std::string &boot);
    int shown(int lo, int hi, uint32_t now_ms);
    double moved(double from, double step, double lo, double hi, uint32_t now_ms);
    void clear();
    // After a break nobody knows which of them arrived
    void forget_turns() { _sent.clear(); }
    // Another value is there: a place was meant for the one before, whatever turns are for
    void forget_places();
    // Gives the turns shown before they were sent (numbered UNSENT) the number they went out with
    void renumber(uint32_t n);
    static constexpr uint32_t UNSENT = 0xFFFFFFFFu;

private:
    struct Sent {
        uint32_t n;
        int delta;
        uint32_t at_ms;
        std::optional<double> to{};     // In place of `delta`
    };
    void expire(uint32_t now_ms);
    int _base = 0;
    std::vector<Sent> _sent;
};

// Lets a dial stop on a mark: "A dial stops on a mark" in XLINK_PROTOCOL.md. One for each dial. It goes by where the dial has
// come from, and by no time.
class Stops {
public:
    // What a dial changes, in the numbers that are drawn
    struct Way {
        const std::string &affordance;
        const std::string &subject;
        double value;               // As it is shown, with the turns before this one
        double min;
        double max;
        double step;
        const std::vector<double> &marks;
    };
    // How many of these steps the value goes
    int turn(const Way &way, int steps);
    void forget() { _on.reset(); }

private:
    struct On {
        std::string affordance;
        std::string subject;
        double value;
        int to;
    };
    // The mark that the dial has come onto, and in which direction. A step on from there does nothing, once
    std::optional<On> _on;
};

} // namespace xlinx
