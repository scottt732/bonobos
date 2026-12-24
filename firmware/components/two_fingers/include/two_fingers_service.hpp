#pragma once

#include "two_fingers.hpp"

// Taps and swipes with two fingers, for whoever is in front. LVGL never gets them. Call these with its lock held.
namespace two_fingers {

using Listener = void (*)(TwoFingers::What what, void *user);

void start();
// In LVGL's task, outside of its reading of the glass, so it may change widgets. One listener at a time.
void listen(Listener listener, void *user);
void stop_listening(void *user);

}
