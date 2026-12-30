#pragma once

#include <optional>

// Fingers as a platform hears of them: any number at once, each with a number of its own from when it comes down until it is gone, and with its pressure where the hardware gives one. LVGL has
// one and no pressure. So what is played with several takes them by finger_down(), finger_move() and finger_up(), and LVGL's one goes the same way
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit

struct Finger {
    int id = 0;                             // The platform's own. LVGL's one is ONLY_FINGER
    float x = 0, y = 0;                     // On the surface, from 0 to 1: to the right, and up
    std::optional<float> pressure{};        // From 0 to 1. Nothing: the hardware doesn't say, and that isn't 0
    std::optional<float> speed{};           // How fast it came down, or went up: from 0 to 1. Nothing: nobody measured it
};
constexpr int ONLY_FINGER = -1, DIAL_FINGER = -2;       // LVGL's, and the dial, which plays as one

} // namespace arx
