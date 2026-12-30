#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ranges.hpp"
#include "reasons.hpp"

// What the components on the screen can do, as plain data, so that something else can offer the same: another device,
// a voice, a test. Nothing in here knows about LVGL or how a component looks. The words are those of xlinx's affordance
// documents; json.hpp writes one.
namespace arx {

enum class Kind : uint8_t {
    Action,         // Something to do once
    Toggle,         // On or off
    Range,          // A number between two others
    List,           // Things to move through and pick from
    Reading,        // A value to look at. Nobody can do anything with it
};

struct Item {
    std::string id{}, label{};
    bool chosen = false;        // Not the same as focused: a list can be on one item while another is chosen
};

// What an action asks for besides a press, as it can't be undone
enum class Confirm : uint8_t {
    None,
    Hold,           // Held for a while
    Slide,          // Slid all the way
    Read,           // A text that is read to its end: Affordance::read_first
};

struct Affordance {
    std::string id{};           // Letters, digits, - and _, at most 64. Unique among those on the screen
    std::string label{};
    Kind kind = Kind::Action;
    bool enabled = true;
    std::string why_disabled{};     // For a person, if the app said it
    bool primary = false;       // The one a plain press should do, if there is one

    // Fields: what they say about themselves beside their value
    bool required = false;
    bool changed = false;           // Not sent yet
    Reason why_not{};               // It won't do as it is
    std::string now{};              // What it is elsewhere by now, if that is something else

    Confirm confirm = Confirm::None;    // Action: only Op::Confirm does it, and Op::Invoke is refused
    std::string read_first{};   // Action: all that a person has to have before them who confirms it

    std::string choose_from{};  // Action: the list its option comes from, or empty

    bool on = false;            // Toggle

    float value = 0, min = 0, max = 100, step = 1;      // Range, and of a Reading the value
    std::string text{};             // Reading: in place of the number, such as "Open"
    // Range, Toggle and Reading: nobody knows it. A range's value is `min` then, only to have a number, and a toggle's `on` is false. Both can be set, by whoever says to what. Nothing says what one step more would be, or the other way
    bool unknown = false;
    std::string unit{};
    // What is written in place of the number and its unit, if somebody says it. Empty: the app has words for it, and none for this value yet, so nobody writes a number. Nothing: whoever draws it writes the number
    std::optional<std::string> says{};
    int steps = 0;                  // More than 0: it has a scale, and so many whole steps. Then `step` means nothing, and a nudge goes from `at`
    int at = 0;                     // The one that `value` is on
    ValueScale scale{};             // Which values they are. For who wants to draw the way: where it is follows from `at`
    std::optional<float> standard{};        // What it starts with, or is put back to: `default`
    std::vector<Mark> marks{};      // Values that matter, from the lowest on
    bool sprung = false;            // It goes back to `standard` when a hand lets go of it. What others set stays
    bool must_reach = false;        // Range: a control with a place of its own has to reach the value before it changes it, also that of somebody else
    std::optional<float> control{}; // Where the hand's own control stands, if that is another place than the value. It counts from where it meets it on

    std::string together{};         // The same on all that is one component: the stages of an envelope, the pads of a grid. The id of that component, and nothing to read. It isn't xlinx's `group`, which is a section of a page
    bool passing = false;           // Toggle and Range: it is of the moment, such as how far a song is. Who keeps how a page is leaves it out
    std::optional<bool> standard_on{};      // Toggle: how it begins, or is put back to: `default`
    bool sets = false;              // List: one of its items is what is set, as with radio buttons, and it isn't only gone through. Others see a `choice`: is_choice()
    std::string standard_item{};    // Of a choice: the id of the item that it is put back to: `default`
    bool learning = false;          // It waits to be given a control somewhere else, such as a dial that sends MIDI
    std::string assigned{};         // Which one it has, in the app's words

    bool held = false;              // Toggle, and an action that is pressed for as long as a hand is on it: somebody has it, or keeps it. What a dial does then is for that one

    std::vector<Item> items{};  // List: all of them, or a part around the focus
    int items_start = 0;        // Where items[0] is in the whole list
    int focused = -1;           // In the whole list
    int total = 0;
};

enum class Op : uint8_t {
    Invoke,         // Action, with `option` if it has choose_from
    Set,            // Toggle and Range: `value`
    Flip,           // Toggle: to `on`. Done if it is so already, and refused without it
    Nudge,          // Range: `delta` steps
    Move,           // List: `delta` items
    Select,         // List: `option`, or the focused item
    Focus,          // List: `index`. Action with choose_from: someone starts choosing
    Blur,           // Undoes Focus
    Confirm,        // Action with `confirm`: `key`, which it can't do without. Who sends it says that a person saw what is there under that key
                    // and meant it. For another program it is what holding or sliding is for a hand
    Choose,         // A choice: `option`, which it can't do without. Otherwise as Select
};

// A whole number that may come from outside: made from NaN, infinity, 1.5 or more than an int has, it isn't one, and says so
class Whole {
public:
    constexpr Whole(int number) : _number(number) {}
    Whole(double number);
    Whole(float number) : Whole(static_cast<double>(number)) {}
    constexpr operator int() const { return _number; }
    constexpr bool is_one() const { return _is; }

private:
    int _number = 0;
    bool _is = true;
};

// A number that may be left out
class Given {
public:
    constexpr Given() = default;
    constexpr Given(float number) : _number(number), _is(true) {}
    constexpr operator float() const { return _number; }
    constexpr bool is_there() const { return _is; }

private:
    float _number = 0;
    bool _is = false;
};

struct Operation {
    Op op = Op::Invoke;
    Whole delta = 0;
    Given value{};              // A toggle is set with 0 or 1
    std::string option{};
    Whole index = -1;
    std::optional<bool> on{};
    std::string key{};          // Of the context it was made for, as the document has it. Empty: whichever is there now
    std::optional<Whole> at{};  // Set, in place of `value`: this step of a range that has them
    bool none = false;          // Set and Invoke: `option` is there and is the empty text. So a field that may be empty gets nothing in it. One that was only left out says nothing, and is refused
};

enum class Result : uint8_t {
    Done,
    Unsupported,        // Not something this kind does
    Unknown,            // No such affordance on the screen
    BadArguments,
    UnknownOption,
    NoEffect,           // It is disabled, or already at its end
    StaleContext,       // It was made for another page, or for something that isn't on top any more
};
// What came of an operation. It is a Result, and says after a nudge or a set that was done where that led: a value goes to the nearest step, and who has a dial somewhere else can stop on a mark
struct Answer {
    Result result = Result::Done;
    std::optional<int> at{};    // The step, if it has a scale
    std::optional<Mark> mark{}; // The mark that it is on
    Answer(Result result) : result(result) {}
    operator Result() const { return result; }
};
constexpr int MOST_CHOICES = 256;               // As many as a document takes
bool is_choice(const Affordance &one);          // Which one is set, where all of them are there to be said: from 1 to so many
const char *name_of(Confirm confirm);           // "hold", "slide", "read", or nullptr
const char *error_key(Result result);           // As xlinx names them, or nullptr for Done
bool makes_sense(const Operation &operation);   // Its numbers are numbers. Registry and Component ask this before anything else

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
    bool can_leave = true;      // With `back`, which is only offered then
};

class Registry {
public:
    void add(Source *source, uint32_t context = 0);     // The key of the context it is in. 0 is the screen itself
    void remove(Source *source);
    // Of what is on top now. What a dialog covers isn't offered.
    std::vector<Affordance> list() const;
    std::vector<Context> contexts() const;              // Bottom first
    // What names one appearance of a context, such as "dialog#4". An operation that was made for it can say so: Operation::key
    std::string key_of(const Context &context) const;
    std::string key() const;                            // Of the one whose affordances list() has
    // Makes the keys differ from those before a restart: main#b1.0
    void set_boot(std::string boot) { _boot = std::move(boot); }
    const std::string &boot() const { return _boot; }
    Answer operate(const std::string &id, const Operation &operation);

    uint32_t seq() const { return _seq; }               // Rises with every change
    // Called soon after something changed, once for many changes together
    void on_change(std::function<void()> told) { _told = std::move(told); }

    std::string entered() const;                        // The action someone is choosing for, as long as it is offered

    // For the stage
    void changed() { _seq++; }
    void tell() const;
    void open(Context context);
    void close(uint32_t key);
    void clear();                                       // All of it is gone
    void renew(uint32_t before, uint32_t key);          // The key of a context changes
    void sort(const std::vector<Source *> &order);      // What isn't among them stays behind those
    void on_back(std::function<bool()> back) { _back = std::move(back); }

private:
    struct Entry {
        Source *source;
        uint32_t context;
    };
    const Context &top() const;         // The topmost context that isn't owned
    bool can_go_back() const;

    std::vector<Entry> _entries;
    std::vector<Context> _contexts = {{"main", 0, {}}};
    std::function<void()> _told;
    std::function<bool()> _back;
    std::string _entered, _boot;
    const Source *_entered_in = nullptr;
    uint32_t _seq = 0;
    std::shared_ptr<bool> _here = std::make_shared<bool>(true);     // To know after a call whether this is still there
};

// Ids have at most 64 letters. A longer one, made of several, keeps its first 55, and then has a hyphen and eight hex digits for all of it: what makes two different is often at
// their end. The digits are the FNV-1a of its bytes in 32 bits. list() and operate() do that by themselves
std::string fitted_id(std::string id);

// "Living room" becomes living-room. Empty if nothing of it can be in an id
std::string make_id(const std::string &label);

// Ids for things below each other: from their labels where they have none, or else item-5 for the fifth. One that is taken gets a
// number: intro, intro-2
void give_ids(std::vector<std::string> &ids, const std::vector<std::string> &labels);
template <class T> void give_ids(std::vector<T> &items)
{
    std::vector<std::string> ids, labels;
    for (const T &one : items) {
        ids.push_back(one.id);
        labels.push_back(one.label);
    }
    give_ids(ids, labels);
    for (size_t i = 0; i < items.size(); i++) {
        items[i].id = std::move(ids[i]);
    }
}

// The same for any number of things that are asked for one by one. It keeps one number for each, and only if some repeat
class Names {
public:
    // `base` gives the id of one, made from its label or not. Asks for all of them, once
    void read(int count, const std::function<std::string(int)> &base);
    void forget() { _read = false; }
    bool known() const { return _read; }
    std::string name(int index, const std::string &base) const;

private:
    std::vector<uint16_t> _times;       // 0 and 1: nothing is added
    bool _read = false;
};

} // namespace arx
