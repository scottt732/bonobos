#include "home_status.hpp"

namespace esp_brookesia::apps {

bool home_waits(const HomeStatus &status)
{
    return status.on && status.network && !status.connected;
}

bool home_needs_help(const HomeStatus &status)
{
    return status.on && status.connected && status.answers == false;
}

std::string home_summary(const HomeStatus &status)
{
    if (!status.on) {
        return "Off";
    }
    if (!status.connected) {
        return "Not connected";
    }
    if (home_needs_help(status)) {
        return status.ever_answered ? "Doesn't answer" : "Not allowed yet";
    }
    return "Connected";
}

std::string home_text(const HomeStatus &status)
{
    if (!status.on) {
        return "Home Assistant can't find or use this device. Voice and the apps that use Home Assistant don't work.";
    }
    if (!status.network) {
        return "Waiting for Wi-Fi.";
    }
    if (!status.connected) {
        return "Waiting for Home Assistant. If this device is new, open Settings > Devices & services there. It shows up by itself, "
               "and you only have to add it.";
    }
    if (!status.answers) {
        return "Connected. Asking if this device may do things there...";
    }
    if (*status.answers) {
        return "Connected, and this device may do things there.";
    }
    return std::string(status.ever_answered ? "Connected, but Home Assistant stopped answering. Check there that it still allows this: "
                                            : "Connected, but this device may not do things there yet. To allow it: ") +
           "Settings > Devices & services > ESPHome, then this device's options, and turn on \"Allow the device to perform Home "
           "Assistant actions\".";
}

} // namespace esp_brookesia::apps
