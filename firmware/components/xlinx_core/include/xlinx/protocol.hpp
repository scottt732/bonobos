// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/protocol.hpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "xlinx/model.hpp"

namespace xlinx {

struct Topics {
    std::string prefix;
    std::string device;

    std::string device_base() const { return prefix + "/devices/" + device + "/v1"; }
    std::string availability() const { return device_base() + "/availability"; }
    std::string capability(const char *kind) const { return device_base() + "/capabilities/" + kind; }
    // What others ask the board to do, with what the board offers as the last part
    std::string operations() const { return prefix + "/endpoints/device:" + device + "/v1/ops/"; }
    std::string answer(const std::string &correlation) const { return device_base() + "/cmd/status/" + correlation; }
    // What the board measures and offers, for other devices to show
    std::string page() const { return device_base() + "/page"; }
    std::string input() const { return device_base() + "/input"; }
    std::string state() const { return prefix + "/endpoints/device:" + device + "/v1/state"; }
    // The values of others that a person has picked for what the board said in `follows`
    std::string follows() const { return prefix + "/endpoints/device:" + device + "/v1/follows"; }
    // What the controls with the hint `adjust` change
    std::string dials() const { return prefix + "/bindings/" + device + "/v1/dials"; }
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
    std::string view;               // What every control means here, as an opaque name. It goes back with every input.
    std::string subject;            // What a press here acts on, or empty. It goes back with every press and gesture.
    int depth = 0;
    // Something came that can't be shown, being damaged or too long: say so, instead of an empty screen. Not for a
    // scene type this SDK doesn't know, nor when there is nothing at all.
    bool unreadable = false;
    bool is_private = false;        // What it shows isn't for keeping: write it into no log and no file
    std::string bound_app_id;       // From the `binding` base scene, else empty
    // From the same scene, only for a device without a screen: the inputs that do something now, such as "dial" and
    // "press.long". None: the engine can't say.
    std::optional<std::vector<std::string>> controls;
    // At most one of these, by scene_type
    std::optional<Gallery> gallery;
    std::optional<Rows> rows;
    std::optional<Panel> panel;
    std::optional<Value> value;
    // What is on the board's own keys, for one that says how many it has. A press on one is a tap that names its id
    std::vector<PanelEntry> keys;
    std::optional<Notice> notice;
    std::optional<Waiting> waiting;
    std::optional<Menu> menu;
    std::optional<Sign> sign;       // What a sign was told last. Show LinkState::View::sign: this may no longer be so

    // Something this SDK can draw
    bool drawable() const { return gallery || rows || panel || value; }
};

// None for what isn't a JSON object
std::optional<DeviceState> parse_device_state(const char *json, size_t len);
// The same into one that is there already and new. False, and nothing in it, for what isn't a JSON object. A DeviceState
// is large for the stack of a board's task: keep it on the heap.
bool parse_device_state(const char *json, size_t len, DeviceState &state);

// What the controls with the hint `adjust` change
struct DialsState {
    std::string binding_id;         // With another one, turns made before are not meant for it
    std::optional<Mark> ack;
    std::map<std::string, Dial> dials;  // By the control's id. One without a range to show it in isn't here
    std::map<std::string, NamedButton> buttons; // By the button's id: those whose name is on this page
};

// None for what isn't a JSON object
std::optional<DialsState> parse_dials(const char *json, size_t len);

// Whether an engine's `web` message says that it understands this addition
bool understands(const char *json, size_t len, const char *addition);

// view: DeviceState::view of the scene that the person saw. An empty one is left out.
std::string turn_payload(const char *control, int delta, const Mark &input, const std::string &view = {});
// what: "delta", or "value" for a place. range and subject say what it was made for; an empty subject is left out.
std::string adjust_payload(const char *control, const char *what, double amount, const std::string &range,
                           const std::string &subject, const Mark &input, const std::string &view = {});
std::string press_payload(const char *control, bool held, const std::string &subject, const Mark &input, const std::string &view = {}, bool read = false);

// What a gesture was made on. Each may be empty.
struct Touched {
    std::string target;             // The id of the entry
    std::string item;               // The id of the picture that the person saw selected, where pictures have marks
    std::string hit;                // The id of the one under the finger, if several are shown
    std::string subject;            // DeviceState::subject
};

std::string gesture_payload(const char *control, const char *gesture, const Touched &on, const Mark &input, const std::string &view = {}, bool read = false);

// A finger that puts one of several ranges of the screen somewhere: which one, and where, from 0 to 1
std::string drag_payload(const char *control, const std::string &range, double share, const Mark &input, const std::string &view);

// Something that the board measures
struct Reading {
    std::string id;                     // Letters, digits, - and _
    std::string label;
    std::string unit;
    std::optional<double> value;        // None: there is nothing to say now
    int decimals = 1;                   // As many as are worth reading
    // In place of a number, such as "Open". Any bytes: what isn't UTF-8 is left out, and it is cut after 24 characters
    std::string text = {};
    std::string icon = {};              // A name of protocol/icons.json
    // Screens that can draw it show how it came to where it is: how many seconds a point of that line stands for, from
    // 10 to 720. The engine keeps them, and the board nothing. 0: no line
    int past = 0;
    // Then it is something that happens, such as a doorbell, and this is how often it has since the board started. It has no value
    std::optional<uint32_t> count = std::nullopt;
    // What the number is, so that a device can show it in the unit of whoever reads it: temperature, or temperature_change for a
    // difference, with °C or °F. Empty: it is shown as it is
    std::string measures = {};
};

// Something of the board that others may change. The engine sends nothing for it until a person has allowed the board to
// be changed, and asks them again when one is added or gets another name.
struct Offer {
    enum class Kind { Switch, Number, Button, Choice };
    struct Option { std::string id, label; };
    Kind kind = Kind::Button;
    std::string id;                     // As that of a reading, and another one
    std::string label;
    std::optional<bool> on{};           // Of a switch. None: not known yet, so it can't be used
    std::optional<double> value{};      // Of a number, too
    double min = 0, max = 100, step = 1;
    std::string unit{};
    std::string icon{};                 // A name of protocol/icons.json
    std::vector<Option> options{};      // Of a choice: what there is to choose from
    std::optional<std::string> selected{};      // The id of one of them. Another: it is at one that others may not choose, and they can choose. None: not known yet, so it can't be used
    std::optional<double> back_to{};    // What "Reset" on a device puts a number to, on one of its steps
    std::optional<bool> on_first{};     // How a switch begins, for "As it begins" in the presets
    std::string option_first{};         // The same for a choice: the id of one of its options. "Reset" goes there, too
    bool passing = false;               // Of the moment, such as how far a blind is: a preset leaves it out. For a switch or a number
    bool assumed = false;               // How it is is what was sent last, and nothing says whether it is so, as with infrared. Not for a button
    std::string measures{};             // Of a number: as that of a reading
};

// Which input of a device the board has dealt with last, by the device's id
using Applied = std::vector<std::pair<std::string, Mark>>;

// Empty without either. The engine takes 16 of them together, and 4 KiB. run: what the counts are of, another one after each start
std::string page_payload(const std::vector<Reading> &readings, const std::vector<Offer> &offers, const Applied &applied,
                         uint32_t seq, const std::string &run = {});

// What somebody did on another device
struct Operation {
    std::string offer, op, correlation, device;
    std::optional<Mark> input;
    std::optional<bool> on;
    std::optional<double> value, delta;
    std::string option{};
};

// None if nobody could be answered
std::optional<Operation> parse_operation(const std::string &offer, const char *json, size_t len);

// null: it went well. text: why not, for the person who did it. At most 64 bytes of it are sent
std::string answer_payload(const char *error_key, const std::string &text = {});

// A control with the hint `adjust`
struct Adjuster {
    std::string id;
    bool has_place = false;             // Of the kind `absolute`, such as a fader
};

// One value that the board hears of somebody else, or that nobody knows it: the app is away, says nothing, or a person has
// picked none. So there is no way to a value without saying what counts then.
class Heard {
public:
    struct Said {
        bool is_assumed = false;
        std::optional<double> value{}, min{}, max{};
        std::optional<bool> on{};
        std::optional<std::string> text{};
    };
    Heard() = default;
    explicit Heard(Said said) : _said(std::move(said)) {}

    bool is_known() const { return _said.has_value(); }
    // The app isn't sure that it is so
    bool is_assumed() const { return _said && _said->is_assumed; }
    // Of a number
    double value_or(double otherwise) const { return _said ? _said->value.value_or(otherwise) : otherwise; }
    // From 0 to 1, of a number that has limits
    double share_or(double otherwise) const;
    // Of a switch
    bool on_or(bool otherwise) const { return _said ? _said->on.value_or(otherwise) : otherwise; }
    // As a person reads it, such as "35 %". Of a number, and of words
    std::string text_or(std::string otherwise) const { return _said && _said->text ? *_said->text : otherwise; }

    bool operator==(const Heard &other) const;
    bool operator!=(const Heard &other) const { return !(*this == other); }

private:
    std::optional<Said> _said;
};

// How often something has happened elsewhere, such as a doorbell
struct Happened {
    uint32_t times = 0;                 // As it was heard here at once
    uint32_t missed = 0;                // While it couldn't be: a chime leaves these out, and a counter adds them
};

// What is counted, in which run, and how often by now
struct Count {
    std::string of, run;
    uint64_t count = 0;
    std::string since{};                // Another one if the engine or the app was away meanwhile
};

struct Follows {
    std::string engine;                 // Who says so
    std::map<std::string, Heard> heard; // By the id that the board gave it
    std::map<std::string, Count> counts{};  // Of those that happen
};

// What a program was told last of one of them, so that it is told once at the start, when nobody knows anything yet, and then each time
// that it is another.
class LastHeard {
public:
    // What to tell it now, if anything. all: as LinkState::heard(seen) gives it, none if nothing has come since the last time
    std::optional<Heard> next(const std::string &id, const std::optional<std::map<std::string, Heard>> &all);

private:
    std::optional<Heard> _last;         // None: it has never been told anything
};

// All that has happened since the start of the board, of all that it listens to. The first count of anything is only where it begins
class Tally {
public:
    // Each time that it may be another now. now: what is known, so nothing without a connection
    void hear(const std::map<std::string, Count> &now);
    const std::map<std::string, Happened> &all() const { return _all; }

private:
    struct Last {
        Count count;
        bool is_heard = true;           // Nobody has not known it since
    };
    std::map<std::string, Last> _last;
    std::map<std::string, Happened> _all;
};

// None if it is empty or damaged: then nobody knows any of them
std::optional<Follows> parse_follows(const char *json, size_t len);

// The retained capability payloads
struct Capabilities {
    std::string components;
    std::string surfaces;
    std::string metadata;
    bool blind = false;             // The board has no screen, so nothing it gets says what its controls do
    std::vector<std::string> means{};   // The controls that are made for one thing
    std::vector<Adjuster> adjusts{};    // Those that change something beside the main dial, as on the board
    std::vector<std::string> selects{};     // The buttons that use what is highlighted
    std::vector<std::string> backs{};       // The buttons that lead back
    std::vector<std::string> back_gestures{};   // Those on the screen that do
    bool sign = false;              // The board only shows one value: see LinkState::View::sign
    bool follows = false;           // Its metadata has `follows`: see LinkState::heard
    std::vector<std::string> named{};       // The buttons with a name on them: see LinkState::View::buttons
};

// `trusts`: the name of the engine's key, if the device was given one. It then gets pictures from addresses with that key.
std::optional<Capabilities> capabilities_from_board(const char *json, size_t len, const std::string &device_id,
                                                    const std::string &trusts = {});

// The same board with what its program draws: a JSON object with `components` and `surfaces`, in each of them what to add, by
// the id that the board gave it. An object goes into the one that is there, and anything else takes its place:
// {"surfaces": {"screen": {"components": {"fader": {}}, "arxenal": 12}}}. It is for what the engine needs to know. What the board
// itself goes by, such as which button leads back, stays as its description says. None if it isn't an object, or names something that
// the board doesn't have.
std::optional<Capabilities> with_program(const Capabilities &board, const std::string &json);

} // namespace xlinx
