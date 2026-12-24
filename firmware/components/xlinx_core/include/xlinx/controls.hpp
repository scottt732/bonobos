// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/controls.hpp
#pragma once

// For devices without a screen: a contact that becomes presses, and what one light can say.
#include <cstdint>
#include <string>
#include "xlinx/link_state.hpp"

namespace xlinx {

// A push button or any other contact. Call sample() often, at least every 20 ms.
class Button {
public:
    enum class Event { None, Press, Held };
    static constexpr uint32_t BOUNCE_MS = 20, HELD_MS = 500;
    // holds: a long press is something else, so a short one counts only when it is let go
    explicit Button(bool holds) : _holds(holds) {}
    Event sample(bool down, uint32_t now_ms);

private:
    bool _holds;
    bool _down = false;
    bool _done = true;              // This time it has been said
    uint32_t _since = 0;            // When it last changed
};

enum class Light {
    Offline,                        // No broker
    Waiting,                        // Nothing has this device, nothing on it does anything now, or the engine is gone
    Ready,
    Refused,                        // Briefly: the control that was just used does nothing here, or it didn't work
};

const char *word(Light light);

// What a person is told by one light of one colour. A device that shows nothing has no other way.
class StatusLight {
public:
    static constexpr uint32_t REFUSED_MS = 600;     // Three blinks
    // control: "press.long" for a long press
    void used(const std::string &control, const LinkState::View &view, uint32_t now_ms);
    Light says(const LinkState::View &view, uint32_t now_ms);
    bool lit(const LinkState::View &view, uint32_t now_ms);

private:
    bool _refused = false;
    uint32_t _refused_at = 0;
    std::string _notice;            // The last one that was told
};

} // namespace xlinx
