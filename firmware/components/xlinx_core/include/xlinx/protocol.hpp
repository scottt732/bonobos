// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/protocol.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>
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
    // Of every engine; the broker says offline for one that is gone
    std::string engines() const { return prefix + "/engine/+/v1/availability"; }
    // What every engine says about itself, such as the additions to the protocol that it understands
    std::string engines_web() const { return prefix + "/engine/+/v1/web"; }
    // The engine that a topic with this end belongs to, or empty
    std::string engine_of(const std::string &topic, const std::string &end) const;
};

// What the engine shows on this device
struct DeviceState {
    std::string scene_id;
    std::string scene_type;         // The scene's `type`, or empty (the `binding` base has none)
    std::string of;                 // Whose scene it is: another one is another scene, also if all else is alike
    std::string subject;            // What a press here acts on, or empty. It goes back with every press and gesture.
    int depth = 0;
    // Something came that can't be shown, being damaged or too long: say so, instead of an empty screen. Not for a
    // scene type this SDK doesn't know, nor when there is nothing at all.
    bool unreadable = false;
    std::string bound_app_id;       // From the `binding` base scene, else empty
    // From the same scene, only for a device without a screen: the inputs that do something now, such as "dial" and
    // "press.long". None: the engine can't say.
    std::optional<std::vector<std::string>> controls;
    // At most one of these, by scene_type
    std::optional<Gallery> gallery;
    std::optional<Rows> rows;
    std::optional<Panel> panel;
    std::optional<Value> value;
    std::optional<Notice> notice;
    std::optional<Waiting> waiting;
    std::optional<Menu> menu;

    // Something this SDK can draw
    bool drawable() const { return gallery || rows || panel || value; }
};

// None for what isn't a JSON object
std::optional<DeviceState> parse_device_state(const char *json, size_t len);

// Whether an engine's `web` message says that it understands this addition
bool understands(const char *json, size_t len, const char *addition);

std::string turn_payload(const char *control, int delta, const Mark &input);
std::string press_payload(const char *control, bool held, const std::string &subject, const Mark &input);

// What a gesture was made on. Each may be empty.
struct Touched {
    std::string target;             // The id of the entry
    std::string item;               // The id of the picture that the person saw selected, where pictures have marks
    std::string hit;                // The id of the one under the finger, if several are shown
    std::string subject;            // DeviceState::subject
};

std::string gesture_payload(const char *control, const char *gesture, const Touched &on, const Mark &input);

// The retained capability payloads
struct Capabilities {
    std::string components;
    std::string surfaces;
    std::string metadata;
    bool blind = false;             // The board has no screen, so nothing it gets says what its controls do
    std::vector<std::string> means{};   // The controls that are made for one thing
};

// `trusts`: the name of the engine's key, if the device was given one. It then gets pictures from addresses with that key.
std::optional<Capabilities> capabilities_from_board(const char *json, size_t len, const std::string &device_id,
                                                    const std::string &trusts = {});

} // namespace xlinx
