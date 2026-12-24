// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/link_state.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "xlinx/input.hpp"
#include "xlinx/protocol.hpp"
#include "xlinx/trouble.hpp"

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
        // Why it isn't connected, or, while it is, what the broker keeps from it. Null while all is well, and before
        // the first try has ended.
        const Trouble *trouble = nullptr;
        // Only for a board without a screen or with `means`: every engine it has heard of is gone. What they left on
        // the broker is stale.
        bool engine_gone = false;
        // The controls with `means` while no engine is known to understand them. Nothing is sent from these: an older
        // engine would give them another job.
        std::vector<std::string> held_back;

        // For a screen that shows one picture at a time: the id to give gesture() as `item`. Empty unless a tap can
        // change that picture's mark.
        std::string marked_item() const;
    };

    explicit LinkState(LinkConfig config);

    Outgoing will() const;
    std::vector<Outgoing> on_connected();
    std::vector<std::string> subscriptions() const;
    void on_disconnected();
    // A key of protocol/troubles.json, when a connection doesn't come about or the broker doesn't allow a topic
    void on_trouble(const char *key);
    // For a message above MAX_MESSAGE only its length matters: data may be null
    bool on_message(const std::string &topic, const char *data, size_t len);

    // The main dial, which is called "dial"
    void turn(int steps, uint32_t now_ms);
    // Any other turned control, by its id. It moves nothing in the scene.
    void turn(const std::string &control, int steps, uint32_t now_ms);
    // target: the entry it was made on, or empty
    void gesture(const char *name, const std::string &target, uint32_t now_ms);
    // On another component than the screen, such as the device's menu
    // item and hit: see Touched. A board whose gallery says `marks` gives the item with every tap on a picture, or
    // nothing comes of it.
    void gesture(const char *component, const char *name, const std::string &target, uint32_t now_ms,
                 const std::string &item = {}, const std::string &hit = {});
    // A button. held: it was a long press
    void press(const char *component, bool held, uint32_t now_ms);
    std::vector<Outgoing> tick(uint32_t now_ms);
    View view(uint32_t now_ms);
    // The number view() would carry, without copying the state; read it every frame
    uint32_t version(uint32_t now_ms);

private:
    void changed() { ++_version; }
    struct Engine {
        std::optional<bool> online;         // None: not heard of
        bool knows_means = false;
    };

    Outgoing dial(int steps);
    Outgoing beside(const std::string &control, int steps);
    bool hears_engines() const { return _config.caps.blind || !_config.caps.means.empty(); }
    bool on_engine(const std::string &topic, const char *data, size_t len);
    bool holds_back(const std::string &control) const;
    bool means_understood() const;
    Mark act();
    int shown(uint32_t now_ms);
    double value(uint32_t now_ms);

    LinkConfig _config;
    Topics _topics;
    InputCounter _counter;
    StepMerger _merger;
    std::map<std::string, StepMerger> _beside;  // Of the turned controls beside the main dial
    Pace _pace;
    Selection _selection;
    std::vector<Outgoing> _ready;           // In the order they were made, numbered
    uint32_t _last_gesture = 0;
    uint32_t _menu_input = 0;
    uint32_t _acknowledged = 0;             // By the last scene, of this boot's inputs
    DeviceState _state;
    std::map<std::string, Engine> _engines;     // By id
    bool _connected = false;
    const Trouble *_trouble = nullptr;
    bool _old = false;                      // The scene is from before a break, so a tap on it may mean something else
                                            // Subscribing again on every connect brings the retained one, which ends this
    uint32_t _version = 1;
    int _last_shown = -1;
    double _last_value = 0;
};

} // namespace xlinx
