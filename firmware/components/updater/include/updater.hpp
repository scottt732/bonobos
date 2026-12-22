#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

// Firmware updates. Only firmware signed with the same key as the one running is accepted, and one
// that never gets going is undone by the next restart.
namespace updater {

size_t max_size();

/** The board this firmware is for: the name of its folder in boards/ */
const char *board();

/** What an image says about itself. Older firmware doesn't name its board. */
std::string version_of(const uint8_t *firmware, size_t size);
std::string board_of(const uint8_t *firmware, size_t size);

/**
 * Saves the firmware for the next restart. Takes about 20 seconds, on a stack in internal RAM.
 *
 * @param progress  Called with the percentage; returns false to stop
 * @return What went wrong, or null. Nothing has changed then.
 */
const char *save(const uint8_t *firmware, size_t size, const std::function<bool(int percent)> &progress);

// Keeps the running firmware after an update. Call every second from the LVGL task, so that
// reaching it shows the screen works.
void confirm_running(bool wifi_connected);
/** Whether the running firmware stays: false while a restart would still undo it */
bool confirmed();

} // namespace updater
