#pragma once

#include <optional>
#include <string>

// How it stands between this device and Home Assistant, in words for a person. Plain C++ so it can be tested on a computer.
namespace esp_brookesia::apps {

struct HomeStatus {
    bool on = true;                     // Home Assistant may use this device
    bool network = false;
    bool connected = false;
    std::optional<bool> answers;        // Whether it ran the last action. It stays silent if it doesn't allow them.
    bool ever_answered = false;         // Since the device started
};

std::string home_summary(const HomeStatus &status);     // For a list
std::string home_text(const HomeStatus &status);
/** Home Assistant has yet to be told about the device, so its name and address help */
bool home_waits(const HomeStatus &status);
/** Something for the person to do there */
bool home_needs_help(const HomeStatus &status);

} // namespace esp_brookesia::apps
