// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/protocol.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include "xlinx/model.hpp"

namespace xlinx {

struct Topics {
    std::string prefix;
    std::string device;

    std::string device_base() const { return prefix + "/devices/" + device + "/v1"; }
    std::string availability() const { return device_base() + "/availability"; }
    std::string capability(const char *kind) const { return device_base() + "/capabilities/" + kind; }
    std::string input() const { return device_base() + "/input"; }
    std::string state() const { return prefix + "/endpoints/device:" + device + "/v1/state"; }
};

// What the engine shows on this device
struct DeviceState {
    std::string scene_id;
    std::string scene_type;         // The scene's `type`, or empty (the `binding` base has none)
    std::string of;                 // Whose scene it is: another one is another scene, also if all else is alike
    int depth = 0;
    // Something came that can't be shown, being damaged or too long: say so, instead of an empty screen. Not for a
    // scene type this SDK doesn't know, nor when there is nothing at all.
    bool unreadable = false;
    std::string bound_app_id;       // From the `binding` base scene, else empty
    // At most one of these, by scene_type
    std::optional<Gallery> gallery;
    std::optional<Rows> rows;
    std::optional<Panel> panel;
    std::optional<Value> value;
    std::optional<Notice> notice;
    std::optional<Menu> menu;

    // Something this SDK can draw
    bool drawable() const { return gallery || rows || panel || value; }
};

// None for what isn't a JSON object
std::optional<DeviceState> parse_device_state(const char *json, size_t len);

std::string dial_payload(int delta, const Mark &input);
std::string press_payload(const char *control, bool held, const Mark &input);
// target: the id of the entry it was made on, or empty
std::string gesture_payload(const char *control, const char *gesture, const std::string &target, const Mark &input);

// The retained capability payloads
struct Capabilities {
    std::string components;
    std::string surfaces;
    std::string metadata;
};

std::optional<Capabilities> capabilities_from_board(const char *json, size_t len, const std::string &device_id);

} // namespace xlinx
