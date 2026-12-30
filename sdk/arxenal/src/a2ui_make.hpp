#pragma once

// Makes a component from its name and its options as data. What each option becomes goes by its type in the struct, and which there are is in a2ui_making.cpp, which test/a2ui_table.py writes
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <memory>
#include <type_traits>
#include <vector>
#include "../arxenal.hpp"
#include "a2ui_engine.hpp"
#include "names.hpp"

namespace arx::a2ui {

// What a component tells goes through this. It stays the same one while the component does, also when the agent said that anew
struct Wire {
    std::shared_ptr<Engine> engine{};
    Teller teller{};
    Wire() = default;
    Wire(std::shared_ptr<Engine> to, Teller who) : engine(std::move(to)), teller(std::move(who)) {}
    virtual ~Wire() = default;
    virtual void tell(const std::string &call, const JsonValue &args) const         // A test puts an app in its place
    {
        const std::shared_ptr<Engine> there = engine;       // What comes of it may take this away
        there->tell(teller, call, args, true);
    }
};

// What it is given, as data
inline void add_to(JsonValue &args, bool on) { args.items.emplace_back(on); }
inline void add_to(JsonValue &args, int number) { args.items.emplace_back(number); }
inline void add_to(JsonValue &args, const FieldNumber &number) { args.items.push_back(number.is_number() ? JsonValue(static_cast<int>(number)) : number.known() ? JsonValue(std::string()) : JsonValue()); }        // None is the empty text
inline void add_to(JsonValue &args, uint32_t number) { args.items.emplace_back(static_cast<double>(number)); }
inline void add_to(JsonValue &args, float number) { args.items.push_back(std::isfinite(number) ? JsonValue(units::meant(number)) : JsonValue()); }
inline void add_to(JsonValue &args, const std::string &text) { args.items.emplace_back(text); }
inline void add_to(JsonValue &args, const Date &day) { args.items.emplace_back(dates::text(day)); }
inline void add_to(JsonValue &args, SurfaceMode mode) { args.items.emplace_back(name_of(mode)); }
void add_to(JsonValue &args, const std::vector<std::string> &texts);
void add_to(JsonValue &args, const PickedColor &color);     // The five that it has
void add_to(JsonValue &args, const std::vector<RollNote> &notes);
void add_to(JsonValue &args, const RollEdit &edit);
void add_to(JsonValue &args, const MpeNote &note);
void add_to(JsonValue &args, const SurfaceTouch &touch);

template <class T> struct IsOptional : std::false_type {};
template <class T> struct IsOptional<std::optional<T>> : std::true_type {};

class Maker {
public:
    Maker(Stage &stage, lv_obj_t *in, const JsonValue &options, std::shared_ptr<Wire> wire, const App &app) : stage(stage), in(in), app(app), _from(&options), _wire(std::move(wire)) {}

    Stage &stage;
    lv_obj_t *in;
    const App &app;
    std::vector<std::pair<std::string, Component *>> points{};          // The components that options name
    int lines_there = -1;                                               // Of a log: so many of the lines now were its lines before, and it had no others
    std::vector<std::string> changes{};                                 // Of one that is there: the options that are others now. Each is taken out once it is done

    template <class T> void read(const char *name, T &to)
    {
        if (const JsonValue *value = _from->find(name)) {
            const std::string before = _path;
            _path += name;
            get(*value, to);
            _path = before;
        }
    }
    const JsonValue *option(const char *name) const { return _from->find(name); }
    template <class T> T of(const char *name, T otherwise)
    {
        read(name, otherwise);
        return otherwise;
    }

    // Whether one of these is another by now. They count as done then
    bool changed(std::initializer_list<const char *> options);
    void all_changed() { changes.clear(); }
    // What a field can't show leaves what was there, where one that is new begins with something of its own: then it has to be a new one
    template <class T> void hold(T &field, const std::string &text)
    {
        field.hold_value(text);
        if (field.value() != text || !field.known()) {
            changes.emplace_back("value");
        }
    }
    template <class T> void hold(T &field, const std::optional<std::string> &text)
    {
        text ? hold(field, *text) : field.set_unknown();
    }
    // A number that won't do there: one that is made with it shows it, or begins as it does without
    template <class T> void hold(T &field, const FieldNumber &value)
    {
        if (!field.set_value(value)) {
            changes.emplace_back("value");
        }
    }
    void lines(LogView &log, const std::vector<std::string> &now);

    // What isn't an option of its struct
    void clock(MarqueeOptions &o) { still(o.clock); }
    void clock(CountdownOptions &o) { still(o.clock); }
    void clock(StopwatchOptions &o) { still(o.clock); }
    void clock(TransportOptions &o) { still(o.clock); }
    void item(ListOptions &o);
    void item(WheelOptions &) {}
    void marked(CalendarOptions &o);
    void list_of(ChooserOptions &o) { read("list", o.list); }
    void list_of(SearchFieldOptions &o);
    template <class O> void validate(O &o)
    {
        if (option("validate")) {
            o.validate = [wire = _wire](const std::string &text) { return wire->engine->validate(wire->teller, text); };
        }
    }

    template <class... Args> void get(const JsonValue &, std::function<void(Args...)> &to)
    {
        to = [wire = _wire, call = _path](Args... given) {
            JsonValue args = JsonValue::list();
            (add_to(args, given), ...);
            wire->tell(call, args);
        };
    }
    void get(const JsonValue &value, std::string &to) { to = value.text; }
    void get(const JsonValue &value, bool &to) { to = value.on; }
    void get(const JsonValue &value, int &to) { to = value.is(JsonValue::Kind::Text) ? value.text == "fill" ? FILL : NATURAL : to_whole(value.number); }
    void get(const JsonValue &value, FieldNumber &to) { to = value.is(JsonValue::Kind::Null) ? FieldNumber() : value.is(JsonValue::Kind::Text) ? FieldNumber::none() : FieldNumber(to_whole(value.number)); }
    void get(const JsonValue &value, int64_t &to) { to = static_cast<int64_t>(LV_CLAMP(-9e15, value.number, 9e15)); }
    void get(const JsonValue &value, uint32_t &to);                     // A colour, or a length of time
    void get(const JsonValue &value, float &to) { to = value.is(JsonValue::Kind::Number) ? static_cast<float>(value.number) : NAN; }
    void get(const JsonValue &value, double &to) { to = value.number; }
    void get(const JsonValue &value, char &to) { to = value.text.empty() ? '\0' : value.text[0]; }
    void get(const JsonValue &value, const Icon *&to) { to = icon_named(value.text); }
    void get(const JsonValue &value, const lv_image_dsc_t *&to) { to = app.picture ? app.picture(value.text) : nullptr; }
    void get(const JsonValue &value, Date &to) { dates::parse(value.text, DateOrder::YearMonthDay, to); }
    void get(const JsonValue &value, ValueScale &to);
    void get(const JsonValue &value, Says &to);
    void get(const JsonValue &value, Maybe &to) { to = value.is(JsonValue::Kind::Number) ? Maybe(static_cast<float>(value.number)) : Maybe(); }      // Null: nobody knows it
    void get(const JsonValue &value, TransportOptions &to) { inside(value, [&] { part(to); }); }
    void get(const JsonValue &value, ListOptions &to) { inside(value, [&] { part(to); }); }
    template <class E> std::enable_if_t<std::is_enum_v<E>> get(const JsonValue &value, E &to)
    {
        const NameList names = names_of<E>();
        for (size_t i = 0; i < names.count; i++) {
            to = value.text == names.all[i] ? static_cast<E>(i) : to;
        }
    }
    template <class T> std::enable_if_t<IsOptional<T>::value> get(const JsonValue &value, T &to)
    {
        if (value.is(JsonValue::Kind::Null)) {
            to = std::nullopt;                  // Nobody knows it
        } else {
            typename T::value_type one{};
            get(value, one);
            to = one;
        }
    }
    template <class T> void get(const JsonValue &value, std::vector<T> &to)
    {
        to.clear();
        to.reserve(value.items.size());
        for (size_t i = 0; i < value.items.size(); i++) {
            T one{};
            if constexpr (std::is_class_v<T> && !std::is_same_v<T, std::string> && !IsOptional<T>::value && !IsList<T>::value) {
                const std::string before = _path;
                _path += "/" + std::to_string(i);
                inside(value.items[i], [&] { fill(*this, one); });
                _path = before;
            } else {
                get(value.items[i], one);
            }
            to.push_back(std::move(one));
        }
    }

private:
    template <class T> struct IsList : std::false_type {};
    template <class T> struct IsList<std::vector<T>> : std::true_type {};
    template <class Do> void inside(const JsonValue &value, const Do &fill_it)
    {
        const JsonValue *before = std::exchange(_from, &value);
        const std::string path = _path;
        _path += "/";
        fill_it();
        _path = path;
        _from = before;
    }
    void part(TransportOptions &o);
    void part(ListOptions &o);
    void still(Clock &clock)                    // A number says what a clock shows, and it stands there
    {
        if (const JsonValue *at = option("at")) {
            int64_t ms = 0;
            get(*at, ms);
            clock = [ms] { return ms; };
        }
    }

    const JsonValue *_from;
    std::shared_ptr<Wire> _wire;
    std::string _path{};                        // Of the callback that is read now: items/0/
};

struct Making {
    Component *(*make)(Maker &, Component *was) = nullptr;     // `was`: that one is to be so from now on, by `m.changes`
    bool changes = false;                                       // It can do that. Otherwise another option makes it another component
};
extern const Making MAKING[];                   // In the order of KINDS

Component *make_component(const Kind &kind, Maker &m, const std::string &called);       // nullptr if that can't be
bool change_component(const Kind &kind, Maker &m, Component &one, const std::string &called);    // `m.changes` says what is another. False: it has to be made anew
lv_obj_t *content_of(const Kind &kind, Component &one);                                 // Where what is in it goes. nullptr if nothing does, or for a carousel

// Whose functions take no struct, or something else besides
Component *make_icon_button(Maker &m, Component *);
Component *make_spinner(Maker &m, Component *);
Component *make_skeleton(Maker &m, Component *);
Component *make_section(Maker &m, Component *);
Component *make_divider(Maker &m, Component *);
Component *make_timeline(Maker &m, Component *);
Component *make_steps(Maker &m, Component *);
Component *make_breadcrumb(Maker &m, Component *);
Component *make_dots(Maker &m, Component *);
Component *make_popover(Maker &m, Component *);
Component *make_hint(Maker &m, Component *);

} // namespace arx::a2ui
