// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/dials.hpp
#pragma once

// The controls that change something beside the main dial, with the hint `adjust`. LinkState has them; a board
// needs nothing of this file.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "xlinx/input.hpp"
#include "xlinx/protocol.hpp"

namespace xlinx {

// A control with a place of its own. It holds a value from where it reaches or passes it. If the engine says so, a hand only
// has to move it a little.
class Slide {
public:
    Fader fader() const { return {_place, _held}; }
    // What the value is on its way to, while the app hasn't said that it is there
    std::optional<double> ahead() const;
    // dial: null while it has nothing to change
    void move(double share, const Dial *dial);
    // same: it is still that range of that thing. applied: the last input of this boot that the app has applied, or 0
    void hear(const Dial *dial, bool same, uint32_t applied);
    // The place that is to be sent. While one is unanswered only the latest waits, unless `always`.
    std::optional<double> take(uint32_t now_ms, bool always);
    void sent(uint32_t n, uint32_t now_ms);
    void let_go();

private:
    struct Bend {
        double at, value;
    };
    bool takes_hold(std::optional<double> before, double share, const Dial &dial);
    // The place that the value gets
    double target(double share) const;

    std::optional<double> _place;
    bool _held = false;
    std::optional<double> _rest;    // Where it was when it last held nothing
    std::optional<Bend> _bent;      // Where it took hold, and where the value was then. None: they are together
    double _goal = 0;
    bool _due = false;
    uint32_t _waits_for = 0;        // The input that isn't acknowledged yet, or 0
    uint32_t _sent_at = 0;
};

// Each has its own turns, so that an ack or another range concerns no other
class Dials {
public:
    // What an input of a control says
    struct Input {
        std::string control;
        const char *what;           // "delta" or "value"
        double amount;
        std::string range, subject; // What it was made for
    };

    explicit Dials(std::vector<Adjuster> board);
    bool any() const { return !_board.empty(); }
    bool has(const std::string &control) const;
    // What came on Topics::dials(); none if it can't be read
    void hear(std::optional<DialsState> said, const std::string &boot);
    void turn(const std::string &control, int detents, uint32_t now_ms);
    void move(const std::string &control, double share, uint32_t now_ms, bool connected);
    // The turns that are due, or without a time all that wait
    std::vector<Input> turns(std::optional<uint32_t> now_ms);
    std::vector<Input> places(uint32_t now_ms, bool always = false);
    // Of those that nobody has allowed: nothing comes of them, and the engine says why
    std::vector<Input> questions() { return std::exchange(_questions, {}); }
    void sent(const std::string &control, uint32_t n, uint32_t now_ms);
    // After a break nobody knows which of them arrived
    void forget_turns();
    // Whether shown() has other values than the last time this was asked, also because time has passed
    bool has_moved(uint32_t now_ms);
    std::map<std::string, Dial> shown(uint32_t now_ms);
    std::map<std::string, Fader> faders() const;

private:
    struct Turned {
        StepMerger merger;
        Pace pace;
        Stops stops;
        Selection ahead;
    };
    struct Touch {
        uint32_t at;
        double place;
    };
    double value(const std::string &control, const Dial &dial, uint32_t now_ms);
    const Dial *dial_of(const std::string &control) const;
    void ask(const std::string &control, const Dial &dial, const char *what, double amount, double place, uint32_t now_ms);

    std::vector<Adjuster> _board;
    std::string _binding;
    std::map<std::string, Dial> _dials;
    std::map<std::string, Turned> _turned;
    std::map<std::string, Slide> _slides;
    std::map<std::string, Touch> _touched;      // Those that may not be changed, and that a hand has moved
    std::vector<Input> _questions;
    std::map<std::string, double> _drawn;       // As has_moved() saw them
};

} // namespace xlinx
