#pragma once

// The renderer of A2UI without a screen: surfaces, messages in and out, and what is on each surface as components with their options. catalogue/a2ui/README.md says what it does, and the numbers in
// brackets are those of the rules in docs/catalogue-round-2.md. a2ui_drawing.cpp draws it
#include <map>
#include <memory>
#include <optional>
#include <set>
#include "../a2ui.hpp"
#include "../entry.hpp"
#include "a2ui_check.hpp"
#include "a2ui_functions.hpp"

namespace arx::a2ui {

// Which component something is told by. It has all that it takes to know whether that still counts
struct Teller {
    uint32_t made = 0;              // Its surface
    std::string key{};              // The component as A2UI calls it, with what it has in a list after a slash, and for a part of one of the basic catalog the name of that after a #: lamp/2-1, day#time
    uint32_t said = 0;              // When the agent said it
    std::string opens{};            // The key of the modal that a press opens besides
};

// One component as the kit takes it
struct Entry {
    Teller teller{};
    std::string component{};        // As in components.json, or in_a_row and in_a_column
    JsonValue options = JsonValue::object();        // A callback that there is is true
    std::string called{};           // What it is to who doesn't see it
    bool has_children = false, validates = false;
    std::vector<Entry> children{};
    struct Page;
    std::vector<Page> pages{};
    std::vector<std::pair<std::string, std::string>> points{};      // The options that name another component, and its key
};
struct Entry::Page {
    std::string label{};
    std::vector<Entry> children{};
};
using Entries = std::vector<Entry>;

void with_own(std::optional<JsonValue> &value, const std::string &option, const std::vector<std::pair<std::string, JsonValue>> &own, const std::vector<int> &places);

class Engine {
public:
    explicit Engine(App app);

    void receive(const std::string &message);
    std::vector<std::string> surfaces() const;
    struct Drawn {
        uint32_t made = 0;                      // Another number for each surface that was ever made. 0: there is none
        std::shared_ptr<const Entries> entries{};
        int pictures = 0;                       // Another number once the app has other pictures
    };
    Drawn drawn(const std::string &surface) const;
    bool by_person() const { return _by_person; }
    size_t bytes(const std::string &surface) const;

    // A person did something. `call`: the callback, also of a part: on_change, items/0/on_press, transport/on_play. `args`: a list of what it tells. `shows`: the component that tells it shows it by now
    void tell(const Teller &teller, const std::string &call, const JsonValue &args, bool shows = false);
    Verdict validate(const Teller &teller, const std::string &text);
    // What a component told just now, and so shows whatever there was before. nullptr for all others
    struct Shows {
        uint32_t made = 0;
        std::string key{};
        std::vector<std::pair<std::string, std::optional<JsonValue>>> options{};     // With what each is by that, unless only a part of a list is another one
        bool failed = false;                    // There was no place for it
    };
    const Shows *shows(const Teller &teller) const;

    const App &app() const { return _app; }
    void close() { _closed = true; }            // The app has none any more, though something may still tell it something
    int listen(std::function<void()> told);     // Once all is as it is now, and before the agent hears of it
    void forget(int listener);
    void tell_all();
    // While a view is being drawn what comes of it, such as a wheel that springs back as it goes, is told to nobody: an app could take the view away meanwhile. It is told right after
    void hold() { _held++; }
    void release();
    void pictures_changed();

private:
    using Way = a2ui::Way;
    struct Place {                              // Where in the data a component is, if it is made from a list
        std::string scope{}, ending{};
        int index = -1;
    };
    struct Said {                               // A component as the agent said it
        std::string id{};
        const Kind *kind = nullptr;
        Catalog catalog = Catalog::Ours;
        uint32_t said = 0;
        size_t bytes = 0;
        JsonValue raw{};
    };
    struct Shown : Place {
        std::string key{}, id{};
        uint32_t said = 0;
    };
    struct Numbered {                           // The things of a list that have no ids
        std::vector<uint64_t> things{};         // What each was, as a number: the things themselves would be the data once more
        std::vector<int> numbers{};
        int last = 0;                           // The highest that was ever given
    };
    using Own = std::vector<std::pair<std::string, JsonValue>>;
    struct Surface {
        std::string id{};
        uint32_t made = 0;
        std::optional<std::string> catalog{};
        bool sends_data = false;
        JsonValue data = JsonValue::object();
        size_t bytes = 0;                       // Of the components
        std::map<std::string, Said> components{};
        std::map<std::string, Own> own{};       // What a person changed and nothing in the data has a place for, by the key of the component and then by the option (160)
        std::set<std::string> closed{};         // By their keys (159)
        std::set<std::string> secrets{};        // Places that a secret was in (168)
        std::set<std::string> typed{};          // Places that a person put something in, and the agent nothing since
        std::map<std::string, Numbered> lists{};
        int last = 0;                           // Of lists that are forgotten
        std::map<uint64_t, uint64_t> told{};    // What the agent heard is wrong, and still is, with what it is about
        std::map<std::string, Shown> shown{};
        std::shared_ptr<const Entries> entries = std::make_shared<Entries>();
    };
    enum class Sees : uint8_t { Nothing, IfAsked, All };        // Of what is secret: nothing, only if just that is asked for, or all
    struct Context {
        Surface &surface;
        Place place{};
        Catalog catalog = Catalog::None;
        Sees sees = Sees::Nothing;
        bool by_person = false;
        const std::string *instead = nullptr;   // This place has another value, for a text that isn't in the data yet
        const JsonValue *instead_value = nullptr;
    };
    struct Told {
        uint64_t name;                          // Of what it is about
        uint64_t what;
        const char *code;
        std::string message;
    };
    struct Making {                             // While a surface is put together
        Surface &surface;
        std::map<std::string, Shown> shown{};
        std::map<std::string, Numbered> lists{};
        Entries over{};
        std::vector<Told> told{};
        std::set<uint64_t> typed{};             // What goes by what a person typed, whether it is right or not
    };
    // A value in the data, or one of its own. nullptr: there is nothing
    class Got {
    public:
        const JsonValue *get() const { return _owns ? &_own : _there; }
        void is(const JsonValue *there) { _there = there, _owns = false; }
        void is(JsonValue own) { _own = std::move(own), _owns = true; }
    private:
        const JsonValue *_there = nullptr;
        JsonValue _own{};
        bool _owns = false;
    };

    static void remember(std::set<std::string> &places, const std::string &place);      // Never forgets one, and doesn't grow for ever

    // Messages
    void take(const std::string &message);
    void call_from_agent(const std::string &kind, const JsonValue &body, const Checker &checker);
    void create(JsonValue &body);
    void add_components(Surface &surface, JsonValue &all);
    std::optional<Said> read_component(const Surface &surface, JsonValue &raw, const std::string &path, Checker &checker) const;
    bool leads_to(const Surface &surface, const std::string &from, const std::string &to) const;
    bool put_data(Surface &surface, const std::string &path, const std::string &scope, JsonValue value);
    void error(const char *code, const std::string &surface, const std::string &message, const std::string *path = nullptr);
    void refuse(const std::vector<Problem> &problems, const std::string &surface);
    void send(JsonValue message, std::string data = {});
    void settled();
    Surface *named(const std::string &id) const;

    // Values. What gives a bool is false if it can't be worked out, and `why` says why
    bool read(const std::string &path, const Context &context, Got &to, std::string &why);
    bool find(const JsonValue &raw, const Context &context, Got &to, std::string &why, int depth = 0);
    template <class Args> bool work(const std::string &name, const Args &args, const Context &context, Got &to, std::string &why, int depth);
    bool express(const Expression &one, const Context &context, Got &to, std::string &why, int depth);
    bool fill(const std::string &text, const Context &context, Got &to, std::string &why, int depth);
    bool deep(const JsonValue &raw, const Context &context, JsonValue &to, std::string &why);
    Context context(Surface &surface, const Place &place, Sees sees = Sees::Nothing) const;

    // What is shown
    void make(Surface &surface);
    void note(Making &making, const char *code, const std::string &name, std::string message);
    void went_by(Making &making, const std::string &name);              // Remembers whether that was typed
    void wrong_bound(Making &making, const std::string &name, const char *what, const Values &with = {});
    void build(const std::string &id, const Place &place, int depth, Making &making, Entries &to);
    void inside(const JsonValue *raw, const Place &place, int depth, Making &making, const std::string &name, Entries &to);
    std::vector<std::string> numbered(const std::string &list, const std::vector<JsonValue> &all, size_t count, Making &making);
    // Not in one with those that call them: what is in each other calls these over and over, and only their caller should be on the stack meanwhile
    [[gnu::noinline]] std::vector<std::string> things_of(const JsonValue &raw, const Place &place, Making &making, const std::string &name, std::string &at);
    [[gnu::noinline]] bool options_of(const Said &said, const Shown &one, Making &making, Entry &made);
    [[gnu::noinline]] std::string page_label(const JsonValue &page, size_t at, const Said &said, const Shown &one, Making &making);
    void build_ours(const Said &said, const Shown &one, int depth, Making &making, Entries &to);
    void build_basic(const Said &said, const Shown &one, int depth, Making &making, Entries &to);
    std::optional<JsonValue> now_of(const Said &said, const Shown &one, Making &making, const Property &property, Sees sees = Sees::Nothing);
    [[gnu::noinline]] void basic_picker(const Said &said, const Shown &one, Making &making, Entries &to);
    [[gnu::noinline]] void basic_moment(const Said &said, const Shown &one, Making &making, Entries &to);
    [[gnu::noinline]] void basic_leaf(const Said &said, const Shown &one, Making &making, Entries &to);
    [[gnu::noinline]] Entry basic_tabs(const Said &said, const Shown &one, Making &making, int &at);
    [[gnu::noinline]] void basic_trigger(const Said &said, const Shown &one, Entries &trigger);
    [[gnu::noinline]] void basic_button(const Said &said, const Shown &one, const Entries &content, Making &making, Entries &to);
    void point(Entries &all, Making &making);
    std::optional<JsonValue> value(const JsonValue *raw, const Property &property, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain = false, Sees sees = Sees::Nothing, std::vector<int> *places = nullptr);
    std::optional<JsonValue> value_of(const JsonValue *raw, const Property &property, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain, Sees sees, std::vector<int> *places);
    std::optional<std::string> text(const JsonValue *raw, const std::string &name, const Shown &one, Making &making);
    JsonValue record(const JsonValue &raw, const Property *fields, const Kind *of, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain);
    void add_checks(const Said &said, const Shown &one, Making &making, Entries &to);
    Verdict check(const Said &said, const Shown &one, Surface &surface, Making *making, const std::string *instead = nullptr, const JsonValue *instead_value = nullptr);
    std::string called(const Said &said, const Shown &one, Making &making);
    Entry entry(const char *component, const Said &said, const Shown &one, const char *part = "") const;

    // What a person does
    using Arguments = std::vector<std::pair<std::string, JsonValue>>;
    struct Doing {
        Surface &surface;
        const Said &said;
        const Shown &one;
    };
    Verdict look_at(const Teller &teller, const std::string &text);
    void tell_one(uint32_t made, const std::string &key, uint32_t said, const std::string &part, const std::string &call, const JsonValue &args, bool shows);
    void tell_ours(const Doing &doing, const std::string &call, const JsonValue &args);
    void tell_basic(const Doing &doing, const std::string &part, const JsonValue &args);
    void keep(const Doing &doing, const std::string &option, const JsonValue *raw, JsonValue value);
    void write(const Doing &doing, const Write &write, const Arguments &told);
    std::vector<JsonValue> now(const Doing &doing, const std::string &option, std::vector<int> &places);
    void act(const Doing &doing, const JsonValue &action, JsonValue more);
    std::string along();
    const JsonValue *own_of(const Surface &surface, const std::string &key, const std::string &option) const;

    App _app;
    std::vector<std::unique_ptr<Surface>> _surfaces;
    std::vector<std::pair<int, std::function<void()>>> _listeners;
    std::vector<std::pair<std::string, std::string>> _out;
    int _listener = 0, _pictures = 0;
    uint32_t _made = 0, _said = 0;
    int _held = 0;
    bool _later = false, _settling = false;
    bool _sending = false, _by_person = false, _closed = false;
    bool _touched = false;                      // What is being worked out goes by something that a person typed, or a secret. What is wrong with it then isn't told
    Room _room, _typed_room;                    // The second for patterns that go by what a person typed: else an agent could read by another one that ran out how much there was to do for that
    // What a field was told of its text, until something changes: it asks each time that a part of it is drawn
    std::map<std::string, std::pair<std::string, Verdict>> _verdicts;
    Room _asked_room;                           // For that
    bool _hushed = false;                       // Whether a component is there at all goes by what a person typed, so nothing is told of it
    Shows _shows;
};

JsonValue to_json(const Entries &entries, const std::function<Verdict(const Entry &)> &validate = {});       // In the form of the catalogue's pages

} // namespace arx::a2ui
