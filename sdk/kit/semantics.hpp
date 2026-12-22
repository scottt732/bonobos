#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// What the components on the screen can do, as plain data, so that something else can offer the same: another device,
// a voice, a test. Nothing in here knows about LVGL or how a component looks. The words are those of xlinx's affordance
// documents; json.hpp writes one.
namespace kit {

enum class Kind : uint8_t {
    Action,         // Something to do once
    Toggle,         // On or off
    Range,          // A number between two others
    List,           // Things to move through and pick from
};

struct Item {
    std::string id{}, label{};
    bool chosen = false;        // Not the same as focused: a list can be on one item while another is chosen
};

struct Affordance {
    std::string id{};           // Letters, digits, - and _, at most 64. Unique among those on the screen
    std::string label{};
    Kind kind = Kind::Action;
    bool enabled = true;
    bool primary = false;       // The one a plain press should do, if there is one

    std::string choose_from{};  // Action: the list its option comes from, or empty

    bool on = false;            // Toggle

    float value = 0, min = 0, max = 100, step = 1;      // Range
    std::string unit{};

    std::vector<Item> items{};  // List: all of them, or a part around the focus
    int items_start = 0;        // Where items[0] is in the whole list
    int focused = -1;           // In the whole list
    int total = 0;
};

enum class Op : uint8_t {
    Invoke,         // Action, with `option` if it has choose_from
    Set,            // Toggle and Range: `value`
    Flip,           // Toggle
    Nudge,          // Range: `delta` steps
    Move,           // List: `delta` items
    Select,         // List: `option`, or the focused item
    Focus,          // List: `index`. Action with choose_from: someone starts choosing
    Blur,           // Undoes Focus
};

struct Operation {
    Op op = Op::Invoke;
    int delta = 0;
    float value = 0;
    std::string option{};
    int index = -1;
};

enum class Result : uint8_t {
    Done,
    Unsupported,        // Not something this kind does
    Unknown,            // No such affordance on the screen
    BadArguments,
    UnknownOption,
    NoEffect,           // It is disabled, or already at its end
};
const char *error_key(Result result);           // As xlinx names them, or nullptr for Done

// One thing that offers affordances. Components are; an app can add its own.
class Source {
public:
    virtual void describe(std::vector<Affordance> &to) const = 0;
    virtual Result operate(const std::string &id, const Operation &operation) = 0;
    virtual bool offered() const { return true; }       // False while it is hidden

protected:
    ~Source() = default;
};

// Something open over the rest, such as a dialog
struct Context {
    std::string id{};           // What it is
    uint32_t key = 0;           // This appearance of it
    std::string owner{};        // The affordance that opened it for its own use, or empty
};

class Registry {
public:
    void add(Source *source, uint32_t context = 0);     // The key of the context it is in. 0 is the screen itself
    void remove(Source *source);
    // Of what is on top now. What a dialog covers isn't offered.
    std::vector<Affordance> list() const;
    std::vector<Context> contexts() const;              // Bottom first
    Result operate(const std::string &id, const Operation &operation);

    uint32_t seq() const { return _seq; }               // Rises with every change
    // Called soon after something changed, once for many changes together
    void on_change(std::function<void()> told) { _told = std::move(told); }

    const std::string &entered() const { return _entered; }     // The action someone is choosing for

    // For the stage
    void changed() { _seq++; }
    void tell() const;
    void open(Context context);
    void close(uint32_t key);
    void on_back(std::function<bool()> back) { _back = std::move(back); }

private:
    struct Entry {
        Source *source;
        uint32_t context;
    };
    uint32_t top() const;               // The key of the topmost context that isn't owned

    std::vector<Entry> _entries;
    std::vector<Context> _contexts = {{"main", 0, {}}};
    std::function<void()> _told;
    std::function<bool()> _back;
    std::string _entered;
    uint32_t _seq = 0;
};

// "Living room" becomes living-room
std::string make_id(const std::string &label);

} // namespace kit
