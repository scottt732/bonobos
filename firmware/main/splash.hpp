#pragma once

// The picture between the panel's start and the home screen. Its brightness breathes, which works even while everything
// else is busy, as the panel does that part.
namespace splash {

/** Before LVGL runs: straight into the panel's memory */
void show();

/** Makes LVGL draw the same, over all else. Call before its first frame. */
void hand_over();

/** The home screen is ready: fades over to it. Hold the LVGL lock. */
void finish();

} // namespace splash
