// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/link_state.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "xlinx/input.hpp"
#include "xlinx/protocol.hpp"

namespace xlinx {

struct Outgoing {
    std::string topic;
    std::string payload;
    bool retain = false;
    int qos = 0;
};

struct LinkConfig {
    std::string prefix = "xlinx";
    std::string device_id;
    std::string boot;
    Capabilities caps;
};

// The device side of the protocol, without a network: the caller moves the bytes
class LinkState {
public:
    static constexpr size_t MAX_MESSAGE = 32 * 1024;    // A longer one isn't read
    struct View {
        bool connected = false;
        DeviceState state;
        int shown = -1;                     // The selection to draw, or -1 without one
        double value = 0;                   // The value to draw, in a value scene
        uint32_t menu_input = 0;            // The last gesture on another component than the screen; see Menu::ack
        uint32_t version = 0;
    };

    explicit LinkState(LinkConfig config);

    Outgoing will() const;
    std::vector<Outgoing> on_connected();
    std::vector<std::string> subscriptions() const;
    void on_disconnected();
    // For a message above MAX_MESSAGE only its length matters: data may be null
    bool on_message(const std::string &topic, const char *data, size_t len);

    void turn(int steps, uint32_t now_ms);
    // target: the entry it was made on, or empty
    void gesture(const char *name, const std::string &target, uint32_t now_ms);
    // On another component than the screen, such as the device's menu
    void gesture(const char *component, const char *name, const std::string &target, uint32_t now_ms);
    // A button. held: it was a long press
    void press(const char *component, bool held, uint32_t now_ms);
    std::vector<Outgoing> tick(uint32_t now_ms);
    View view(uint32_t now_ms);
    // The number view() would carry, without copying the state; read it every frame
    uint32_t version(uint32_t now_ms);

private:
    void changed() { ++_version; }
    Outgoing dial(int steps);
    Mark act();
    int shown(uint32_t now_ms);
    double value(uint32_t now_ms);

    LinkConfig _config;
    Topics _topics;
    InputCounter _counter;
    StepMerger _merger;
    Pace _pace;
    Selection _selection;
    std::vector<Outgoing> _ready;           // In the order they were made, numbered
    uint32_t _last_gesture = 0;
    uint32_t _menu_input = 0;
    uint32_t _acknowledged = 0;             // By the last scene, of this boot's inputs
    DeviceState _state;
    bool _connected = false;
    bool _old = false;                      // The scene is from before a break, so a tap on it may mean something else
    uint32_t _version = 1;
    int _last_shown = -1;
    double _last_value = 0;
};

} // namespace xlinx
