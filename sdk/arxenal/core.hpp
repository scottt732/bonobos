#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "paint.hpp"
#include "reasons.hpp"
#include "semantics.hpp"
#include "theme.hpp"
#include "words.hpp"

// What all components share: how long they live, how the dial finds them, and how they are drawn
namespace arx {

class Component;
class Page;
class Stage;

// Something that LVGL may delete at any moment, also while it is being used. It goes away with its LVGL object, and
// waits until calls into it have returned.
//
// This is how all of the kit stays whole whatever a callback of the app does:
//  - What is gone does nothing any more and can still be asked: its object is nullptr, call() tells nobody, and its stage is there as long as it is.
//  - Who calls into the app is Busy meanwhile, or doesn't touch anything of its own afterwards.
//  - Who moves the dial to a component may have to let go of another one first, and that calls back, too: what a finger or a dial then does goes on only if
//    take_dial() or has_dial() says so.
//  - Nothing refers into a container across a call, and what is called is a copy.
class Alive {
public:
    Alive(const Alive &) = delete;
    Alive &operator=(const Alive &) = delete;
    bool alive() const { return _life->alive; }

protected:
    Alive() : _life(new Life{1, true}) {}
    virtual ~Alive();
    void retire();              // Its object is gone. Deletes this, now or when the last call returned.

    struct Busy {               // Keeps it in memory during a call
        explicit Busy(Alive &one) : _one(one) { _one._calls++; }
        ~Busy();
        Busy(const Busy &) = delete;
        Busy &operator=(const Busy &) = delete;
        Alive &_one;
    };
    // While something calls back that nobody waited for, as what is held lets go: then there may be others on the way who are using what goes meanwhile. All of
    // that stays in memory until LVGL's next round
    struct Late {
        Late() { _late++; }
        ~Late() { _late--; }
        Late(const Late &) = delete;
        Late &operator=(const Late &) = delete;
    };

private:
    friend class AnyRef;
    struct Life {
        int refs;
        bool alive;
    };
    void free();
    static void freed(void *self);
    static int _late;           // The kit is for one thread, as LVGL is
    Life *_life;
    int _calls = 0;
    bool _waits = false;        // For LVGL's next round
};

class AnyRef {
public:
    AnyRef() = default;
    explicit AnyRef(Alive *to);
    AnyRef(const AnyRef &other) : AnyRef(other._life) {}
    AnyRef(AnyRef &&other) noexcept : _life(std::exchange(other._life, nullptr)) {}
    AnyRef &operator=(AnyRef other) noexcept
    {
        std::swap(_life, other._life);
        return *this;
    }
    ~AnyRef();
    explicit operator bool() const { return _life && _life->alive; }

private:
    explicit AnyRef(Alive::Life *life);
    Alive::Life *_life = nullptr;
};

// A handle that notices when what it points to is gone: `if (slider) slider->set(3);`
template <class T> class Ref : public AnyRef {
public:
    Ref() = default;
    Ref(T *to) : AnyRef(to), _to(to) {}
    template <class U, class = std::enable_if_t<std::is_convertible_v<U *, T *>>> Ref(const Ref<U> &other) : AnyRef(other), _to(other.get()) {}
    T *operator->() const { return _to; }
    T &operator*() const { return *_to; }
    T *get() const { return *this ? _to : nullptr; }

private:
    T *_to = nullptr;
};

// A number on its way to another. Always starts from where it is, so it can be sent elsewhere halfway.
class Tween {
public:
    Tween(Component &owner, float value) : _owner(owner), _value(value), _to(value) {}
    ~Tween() { stop(); }
    Tween(const Tween &) = delete;
    Tween &operator=(const Tween &) = delete;
    void go(float to, uint32_t ms, bool springy = false);       // 0 ms jumps
    void jump(float to);
    float now() const { return _value; }
    float target() const { return _to; }

private:
    static void step(void *self, int32_t at);
    void stop();

    Component &_owner;
    float _value, _to, _from = 0;
};

// An object inside of a component. An app may delete it by itself, and then this is nullptr
class Inside {
public:
    Inside() = default;
    ~Inside() { forget(); }
    Inside(const Inside &) = delete;
    Inside &operator=(const Inside &) = delete;
    Inside &operator=(lv_obj_t *obj);
    operator lv_obj_t *() const { return _obj; }

private:
    static void gone(lv_event_t *e);
    void forget();
    lv_obj_t *_obj = nullptr;
};

constexpr int NATURAL = 0;      // As wide as what is in it
constexpr int FILL = -1;        // As wide as what it is in

struct Extent {
    int w, h;
};

enum class Part : uint8_t { Other, Page, Row, Accordion, Toast, Hint };  // For those that have to know each other

struct Touch {
    enum Phase : uint8_t { Down, Drag, Up, Cancel } phase;
    int x, y;                   // In the component
    int dx, dy;                 // Since Down
};

// One part of a component that can't be changed now, while the others can: a tempo that follows a clock, a stage of an envelope that this person may not set
struct DisabledPart {
    std::string part{};         // Which, by the component's own word for it: "tempo", "attack", "low". One that it hasn't counts for nothing
    std::string why{};          // For a person: others get it, and it isn't drawn
};

// What an app calls one part of a component, in place of the kit's own word for it
struct PartName {
    std::string part{};         // Which, by the same words as for DisabledPart
    std::string name{};         // Empty: it isn't written, as somebody else writes it. Others hear the kit's word then, as something has to be there
    std::string letter{};       // Where only a letter is written, such as on the switches of a strip. Left out: the first one of the name, and the kit's own if that is empty
};

// What was there when a person came to something, so that it knows when they leave whether anything is another. What the app says in between is where they begin from, but for what it was told by them
class Begun {
public:
    void at(std::string now) { _from = now, _is = std::move(now); }
    void is(const std::string &now, bool by_person)
    {
        if (now != _is) {
            _is = now;
            _from = by_person ? _from : now;
        }
    }
    bool other() const { return _is != _from; }
    const std::string &now() const { return _is; }

private:
    std::string _from, _is;
};

class Component : public Alive, public Source {
public:
    lv_obj_t *obj() const { return _obj; }      // For LVGL's layouts. nullptr once it is gone
    Stage *stage() const { return _stage; }     // Always one, also when that or this is gone: alive() says so
    const std::string &id() const { return _id; }
    const std::string &label() const { return _label; }
    void set_label(std::string label);
    void name(std::string label) { _label = std::move(label); }     // For what shows no text, such as an icon
    bool enabled() const { return _enabled; }
    // Disabled, the dial passes it by, and what it held lets go. `why` is for a person: others get it, and it isn't drawn. What is in it can't be used either then, for the same reason if it has none of its own. Once this can be used
    // again so can those, but for the ones that are disabled by themselves
    void set_enabled(bool enabled, std::string why = {});
    const std::string &why_disabled() const;
    // Of what is several controls together: these parts are dim, the dial passes them by, and neither a finger nor others change them. The app can. Those that aren't in it can be changed again. A component that is one control has no parts, and this does
    // nothing there. While all of it is disabled so are they, each for its own reason if it has one
    void set_disabled_parts(std::vector<DisabledPart> parts);
    const std::vector<DisabledPart> &disabled_parts() const { return _parts_off; }
    // Who has the dial itself, and a scene of its own, says here which part it is on, by the same words. That part has the mark, a stronger one while it is held, on any stage. It is only drawn: the focus of the stage is where it was, nothing is held, no
    // value changes and nobody hears of it. The mark goes by the part and not by the places of the dial, as one place can be for two parts. Empty, or a part that isn't there: no mark
    void set_marked_part(std::string part, bool held = false);
    // What the app calls its parts. All of them anew: a part that isn't in it has the kit's word. Ids don't go by it
    void set_part_names(std::vector<PartName> names);
    const std::vector<PartName> &part_names() const { return _part_names; }
    const std::string &marked_part() const { return _marked; }
    bool marks_held() const { return _marked_held; }
    struct PartMark {
        Box box;
        int radius = 0;
        bool on_light = false;                  // It lies in something that is lit. With one bit the mark is dark there
    };
    PartMark mark_of(int stop) const { return {stop_box(stop), stop_radius(stop)}; }
    virtual std::optional<PartMark> part_mark(const std::string &) const { return {}; }       // Around what the mark goes for this part. Nothing if it isn't there
    void set_hidden(bool hidden);
    void set_width(int width);                  // Pixels, NATURAL or FILL
    Extent size() const { return {_width, _height}; }           // As it was measured last, also before LVGL has laid it out
    // What a form knows about a value. The kit doesn't find out by itself, and neither calls back. Everything with a value can have them
    bool changed_here() const { return _changed_here; }                 // Not sent yet: it has a dot
    void set_changed(bool changed);
    const std::string &now_elsewhere() const { return _now; }           // What it is elsewhere by now, if that is something else
    void set_now(std::string now);
    // It waits to be given a control somewhere else. A person sees that and others hear of it, and it can be used as before. It ends with assign(), or when the app says so, and never by itself
    bool learning() const { return _learning; }
    void set_learning(bool learning);
    void assign(std::string to);                        // It has this one now, such as "CC 74", and doesn't wait any more. Empty: it has none
    const std::string &assigned() const { return _assigned; }
    void remove();                              // Deletes the object, and with it this
    bool can_be_used() const { return _enabled && offered(); }      // Though maybe something covers it

    // The dial. A component has stops, places that can have the focus: a button one, five radio buttons five.
    // One that is busy keeps them, and does nothing when it is pressed.
    virtual int stops() const { return 0; }
    virtual Box stop_box(int) const { return bounds(); }
    virtual bool holds() const { return false; }        // A press keeps the dial on it, and turning changes it
    virtual void activate(int) {}                       // A press, or a tap, on a stop
    virtual void turned(int) {}                         // While it holds the dial
    virtual bool next_part() { return false; }          // A press while it holds the dial: true if there is more to set
    virtual bool can_use(int) const { return true; }    // Whether anything at this stop can be changed now. The dial passes by one where nothing can
    virtual bool keeps_dial() const { return false; }   // Held from the start where it is all there is, such as a list
    virtual bool lets_go_by_itself() const { return true; }     // After 8 seconds without a turn, while it is held
    virtual void taken() {}                             // The dial holds one of its stops from now on, beginning with its first part
    virtual bool marks_focus() const { return false; }  // It draws its own mark
    virtual void stop_reached(int) {}                   // The focus came to one of its stops
    virtual void left() {}                              // The focus went to another component
    virtual void come_to() {}                           // The focus came to it, or to one of those in it, from somewhere else
    virtual void gone_from() {}                         // And it is neither on it nor on one of those in it any more. After left()
    virtual bool enter_key() { return false; }          // Enter on a keyboard that is really there. True if that is something else here than a press: Stage::enter()
    virtual void let_go() {}                            // It isn't held any more
    virtual bool held_down() const { return false; }    // It goes by how long the dial, or a key, is down: pushed()
    virtual void pushed(bool) {}
    virtual bool turns_while_down() const { return false; }     // Turning the dial meanwhile is for it: turned(). Otherwise that ends the press and goes on
    virtual std::string reads() const { return {}; }    // For what only shows something: what it shows in words, for who doesn't see it
    virtual Reason refused() const { return {}; }       // Why what a person just did here came to nothing, until something else happens
    virtual const char *id_endings() const { return ""; }       // What it adds to its id for its parts, such as "-low -high"
    virtual bool typed_into() const { return false; }   // Where letters go. That shows also on a device without a dial, after a touch

    void describe(std::vector<Affordance> &) const override {}
    Result operate(const std::string &id, const Operation &operation) final;
    bool offered() const override;
    static Component *of(lv_obj_t *obj);                // nullptr for objects that aren't ours
    bool takes(int x, int y) const { return !_lets_through || is_drawn(x, y); }         // Whether a finger that comes down there, in the component, is for it
    // Which of its places a finger there is for, in the component: the one that it is on, or else the nearest that is smaller than a finger, if it is no further from that than a finger needs. -1: none
    int finger_stop(int x, int y) const;
    virtual Part part() const { return Part::Other; }
    virtual bool together() const { return false; }     // What it and those in it offer is one component to others: Affordance::together
    virtual void covered() {}                           // Nobody can be at it now: something is over it, it is disabled, or it is hidden, also with what it is in. Before the next thing is done, and maybe more than once
    // What an app still has to hear when this is gone in the middle of it, such as the end of a note that sounds. It has nothing of this in it, as it is told in LVGL's next round, when
    // all that went is gone
    virtual std::function<void()> owes() { return {}; }
    // A press without a length, on one of its places: of a screen reader, a voice, a switch, or a tap for a dial that can't be pressed. For most it is a tap
    virtual void clicked(int stop);
    virtual void shut() {}                              // It is open over others, and what it was opened for can't be used any more

protected:
    Component(lv_obj_t *parent, std::string id, std::string label);
    ~Component() override = default;

    // What components fill in
    virtual Extent measure(int width) = 0;              // Width NATURAL: as wide as it likes. Otherwise it gets this one
    virtual void paint(Painter &) {}
    virtual void paint_after(Painter &) {}              // Over what is inside
    virtual int stop_radius(int) const;
    virtual void restyled() {}                          // The theme changed
    virtual bool touch(const Touch &) { return false; } // Return true to take a drag from the page it is on
    virtual void tapped(int x, int y);                  // Finds the stop under the finger
    virtual Result perform(const std::string &, const Operation &) { return Result::Unsupported; }
    virtual int reach() const { return focus_reach(theme()); }      // How far it draws beyond its box
    virtual void animated(const Tween &) { invalidate(); }
    virtual void enabled_changed() {}
    virtual void relabeled() {}                         // set_label() was called, and `label` is that by now: for one that draws it only if it had one, or keeps it. Not for a name(), which nobody sees
    virtual void parts_changed() {}                     // Others of its parts are disabled now
    virtual void parts_renamed() {}                     // For one that keeps what its parts are called: they, or all of it, have another name now
    virtual bool part_is_off(int) const { return false; }       // Whether one that a hand has, by its number for finger_has(), can't be changed any more
    virtual bool is_drawn(int, int) const { return true; }      // Whether something of it is there, for who says lets_through
    virtual bool says_now() const { return false; }     // It has room of its own for what it is elsewhere, and for its dot
    virtual bool now_goes_below() const { return !says_now(); }         // Or only for its dot

    virtual void lost() {}                              // Disabled or hidden: nobody is at it any more
    // The same as call() with what is nobody's business. The copy that the callback gets is overwritten
    void call_secretly(const std::function<void(const std::string &)> &callback, const std::string &secret);

    // What they use
    const Theme &theme() const;
    uint32_t behind() const;                            // The colour of what it is on
    Box bounds() const { return {0, 0, _width, _height - below()}; }
    virtual std::string now_words() const;              // "Is 40 now"
    int focused_stop() const;                           // -1 without the focus, and while it is drawn where no mark is to be seen: Stage::unseen()
    bool held() const;                                  // The same
    bool taken_before() const;                          // It is held, and a hand may go on with it however it moves. Without a dial nobody sees that a control was touched before, so there only while the finger is at it
    int room_beside(int x) const;                       // From there to the nearer side of the stage, in pixels: more than that is cut off
    bool alone() const;                                 // The dial has nothing else to go to
    uint8_t state() const;                              // Without FOCUSED and HELD for components with several stops
    int pressed_stop() const { return _pressed_stop; }
    void invalidate();
    void invalidate(Box box);
    void resize();                                      // What is in it changed
    virtual void changed();                             // What it says about itself changed. Calls nobody back: that is told in LVGL's next round
    // The dial, or a finger, comes to one of its places. What was held elsewhere lets go first, and that may delete, disable, hide or cover this. False: then
    // what it came for isn't done
    bool take_dial(int stop, bool hold = false);
    bool has_dial() const;                              // It is on this, which can be used. For after what take_dial() does
    bool under_finger() const { return _pressed; }
    // A finger has this part of it from now on, until it is up or was taken away: that part goes by the finger, which is ahead of an app that answers late. Say it before each value that a drag sets
    void finger_has(int part = 0);
    bool has_finger(int part = 0) const;
    // What the app says of a part that a finger has waits until that is up, and only the last of it counts. True: `said` is kept, and is done then. It goes by what is so, and never by how long ago something was
    bool waits(int part, std::function<void()> said);
    // A person set this part, and the app is about to hear of it. What it said before that is older, and doesn't count any more
    void outdated(int part = 0);
    // For what a hand holds in another way, such as one of a platform's several fingers. The first says that it does, and the second that it doesn't any more
    void hand_has(int part);
    void hand_gone(int part);
    const DisabledPart *off(const std::string &part) const;     // Why this part of it can't be changed, or nullptr if it can
    void say_off(Affordance &one, const std::string &part) const;       // That what others see of it can't be changed, if so
    std::string heard_name(const std::string &part, const std::string &otherwise) const;          // What others hear for it: never nothing. The second is the kit's word, here and below
    std::string written_name(const std::string &part, const std::string &otherwise) const;      // What is written for it: nothing, if the app says so
    std::string letter_for(const std::string &part, const std::string &otherwise) const;        // Where a letter stands for it
    // Draws a part, dim if that can't be changed: as strong as the skin draws what is disabled, or with its veil over `box`. Not twice where all of it is disabled
    void paint_part(Painter &p, bool can, Box box, const std::function<void()> &how) const;
    // The same for what is made of many shapes over each other, such as a band of colours: seen through, their seams would show. So it is drawn whole, and what is behind it over that. Nothing else may be in `box`
    void paint_whole_part(Painter &p, bool can, Box box, const std::function<void()> &how) const;
    void set_touchable(bool touchable);
    void let_through(bool lets);                        // A finger that comes down where nothing of it is, by is_drawn(), isn't for it but for what is behind
    uint32_t context() const { return _context; }       // The key of what it is in, or of itself for what is over others
    Affordance about(Kind kind) const;                  // Id, label and enabled are filled in

    // An app is hearing something of this now. What it sets meanwhile is its answer, and nobody's hand: it can say no, or another value, and hears of none of that
    bool telling() const { return _telling > 0; }
    // Last, as it may delete anything, even this component. The callback may put another in its own place, and what it is given may be of this: so it gets copies.
    // What is gone tells nobody
    template <class... Args, class... Given> void call(const std::function<void(Args...)> &callback, Given... given)
    {
        if (callback && alive()) {
            const Busy busy(*this);
            const std::function<void(Args...)> told = callback;
            _telling++;
            told(given...);
            _telling--;
        }
    }

    bool _paints_behind = false;                        // It fills its box, so what is on it has another colour behind it
    uint32_t _ground = 0;

private:
    template <class T, class... Args> friend Ref<T> make(lv_obj_t *parent, Args &&...args);
    friend class Stage;
    friend class Tween;
    static void on_event(lv_event_t *e);
    void handle(lv_event_t *e);
    void press_event(lv_event_code_t code);
    void lose_touch();
    void begin(int width);
    int _telling = 0;
    Box for_finger(Box box) const;      // At least as large as the smallest control, around its middle
    int64_t finger_far(lv_point_t at) const;
    bool finger_near(lv_point_t at) const;      // Beside it, and nothing else is there or nearer
    void make_room_for_finger();
    const Component *inside_of() const; // The nearest one that it is in, or nullptr
    void look_around();                 // Whether it can be used, by itself and by what it is in
    void pass_on();                     // The same for all that is in it
    void paint_mark(Painter &p, const PartMark &mark, bool held) const;
    int below() const;          // Under what it draws itself: what it is elsewhere
    void paint_form(Painter &p) const;
    void finger_gone();         // What waited for it counts
    void drop_parts();          // What a hand has and can't be changed any more, it has no longer
    bool tight(const Box &stop) const;  // There is no room beside that for the mark, between here and the edge of the stage

    lv_obj_t *_obj = nullptr;
    Stage *_stage = nullptr;
    std::optional<Busy> _stage_there;   // It stays in memory as long as this
    std::string _id, _label, _why_disabled, _now, _assigned;
    std::vector<DisabledPart> _parts_off;
    std::vector<PartName> _part_names;
    std::string _marked;                // Of its parts, by who has the dial
    bool _marked_held = false;
    std::vector<int> _in_finger;        // The parts that a finger has
    std::vector<std::pair<int, std::function<void()>>> _said;   // What the app said of these meanwhile
    uint32_t _context = 0;      // The key of what it is in
    int _wanted_width = NATURAL;
    int _width = 0, _height = 0;
    bool _changed_here = false, _learning = false;
    bool _enabled = true, _off = false;     // _off: disabled by itself, and not only by what it is in
    bool _touchable = false, _lets_through = false, _pressed = false, _dragging = false, _measuring = true, _made = false;
    bool _on_stop = false;      // It came down on one of its places, `_pressed_stop`
    bool _lost = false;         // What the finger was doing was ended by something else. Until it comes down anew the rest of it is for nobody
    int _pressed_stop = -1;
    lv_point_t _down = {};
};

template <class T, class... Args> Ref<T> make(lv_obj_t *parent, Args &&...args)
{
    T *one = new T(parent, std::forward<Args>(args)...);
    one->begin(one->_wanted_width);
    return Ref<T>(one);
}

template <class Options, class = void> struct HasNow : std::false_type {};
template <class Options> struct HasNow<Options, std::void_t<decltype(Options::now)>> : std::true_type {};

template <class Options, class = void> struct HasLearning : std::false_type {};
template <class Options> struct HasLearning<Options, std::void_t<decltype(Options::learning)>> : std::true_type {};

template <class Options, class = void> struct HasParts : std::false_type {};
template <class Options> struct HasParts<Options, std::void_t<decltype(Options::disabled_parts)>> : std::true_type {};

template <class Options, class = void> struct HasPartNames : std::false_type {};
template <class Options> struct HasPartNames<Options, std::void_t<decltype(Options::part_names)>> : std::true_type {};

// The same, for options that say how it starts. All controls have these, and those with a value also what a form knows
template <class T, class Options> Ref<T> make_with(lv_obj_t *parent, Options options)
{
    bool changed = false;
    std::string now;
    if constexpr (HasNow<Options>::value) {
        changed = options.changed;
        now = std::move(options.now);
    }
    bool learning = false;
    if constexpr (HasLearning<Options>::value) {
        learning = options.learning;
    }
    std::vector<DisabledPart> parts;
    std::vector<PartName> names;
    std::string marked;
    bool marked_held = false;
    if constexpr (HasParts<Options>::value) {
        parts = std::move(options.disabled_parts);
        marked = std::move(options.marked_part), marked_held = options.marked_part_held;
    }
    if constexpr (HasPartNames<Options>::value) {
        names = std::move(options.part_names);
    }
    const bool disabled = options.disabled, hidden = options.hidden;
    std::string why = std::move(options.why_disabled);
    const Ref<T> one = make<T>(parent, std::move(options));
    one->set_changed(changed);
    one->set_now(std::move(now));
    one->set_learning(learning);
    one->set_part_names(std::move(names));
    one->set_disabled_parts(std::move(parts));
    one->set_marked_part(std::move(marked), marked_held);
    if (disabled) {
        one->set_enabled(false, std::move(why));
    }
    if (hidden) {
        one->set_hidden(true);
    }
    return one;
}

// One screen of components, or a page over it: its theme, its dial, and what is on it. It lives as long as `root`.
class Stage : public Alive {
public:
    static Ref<Stage> create(lv_obj_t *root, const Theme &theme);
    static Stage *of(lv_obj_t *inside);         // The nearest one around an object

    lv_obj_t *root() const { return _root; }
    const Theme &theme() const { return _theme; }
    void set_theme(const Theme &theme);         // Everything there changes, nothing is built again
    void set_skin(const Skin &skin);
    Registry &registry() { return _registry; }

    // What the dial does. One rule everywhere:
    //  - Turning moves the focus, and a press uses what has it.
    //  - With nothing in focus, a press only shows where the dial is. It uses nothing and holds nothing.
    //  - Pressing something with a value holds it: then turning changes the value, until the next press, a tap beside
    //    it, or back(). It also lets go when it is disabled or hidden. Some components let go after 8 seconds without a
    //    turn, too: lets_go_by_itself(). If it is the only control on the screen, turning takes hold of it at once.
    //  - A tap on a control is the same as moving the focus there and pressing.
    //  - A tap beside all controls does nothing else than letting go. With Metrics::dial_turns_only it is a press, while the
    //    mark shows what it is for.
    //    A lit pad has two things to do there: the tap takes it as if it were held down, turning changes its amount, and the next tap lets go. That one switches it if nothing was turned.
    //  - What is held down, by the dial, a key or a finger, and has something to turn meanwhile, gets the turning: a lit pad and its amount.
    //  - With Metrics::no_dial there is nothing to turn, so nothing of all this shows after a finger, and nothing waits for a dial: unseen(). Keys are the dial where there are some: turn() and press()
    void turn(int steps);
    void press();
    // For who knows when the dial goes down and when it comes up again. Most components are pressed as it goes down. One that has to be
    // held is held in between: a press() alone, or a turn before it comes up, isn't enough
    void press_down();
    void press_up();
    // Enter on a keyboard that is really there, for what is typed into: a person is done with it. False if it is for nothing like that, and then it is a press as that of a dial
    bool enter();
    // With when it was, by LVGL's clock. Say it if you know: a loop that was busy comes round late, and how long something was held is what lies between the two
    void press_down(uint32_t at);
    void press_up(uint32_t at);
    // For who has only a click, which says neither when it began nor when it ended: a screen reader, a voice, a switch. It goes there and is a press for all, but never holds anything
    // down. What has to be held asks instead whether it is meant, with a button that has the focus then, and the click on that is the yes. False if it can't be used
    bool click(Component &one, int stop = 0);
    struct Moment {
        uint32_t at = 0;
        bool told = false;      // By who saw it. Otherwise it is only when somebody looked
    };
    const Moment &moment() const { return _moment; }        // Of the press or the finger that is being told of now
    bool keep_down(Component &one, bool down);  // A finger has it, or no longer: what turns_while_down() gets the dial until then. Nothing is pressed. False: it is gone by now
    bool back();                                // Lets go, or closes what is open. False if there is nothing to go back from.
                                                // True for a dialog that can't be left, which stays

    Component *focused() const { return _scopes.back().focus; }
    int focused_stop() const { return _scopes.back().stop; }
    bool held() const { return _scopes.back().held; }
    bool shows_focus() const { return _shows_focus; }
    // No mark is to be drawn, though something has the focus and may be held: there is no dial, and nobody has used a key since the last touch, or a mouse dragged it. The next key goes on from there, and shows it.
    // What is typed into shows it all the same
    bool unseen() const { return without_dial() || _by_mouse; }
    bool marks() const;                 // Whether the mark is drawn
    bool has_dial() const { return !without_dial(); }       // Or somebody uses keys
    // This pointer is a mouse. LVGL can't tell it from a finger, and what a mouse drags needs no mark of the dial around it. nullptr: there is none
    void mouse(lv_indev_t *mouse) { _mouse = mouse; }
    // Not to what something covers. False if that isn't where it is afterwards, or if it can't be used there
    bool focus(Component *on, int stop = 0, bool hold = false);
    void let_go();
    void turn_to(Component *on, int stop);      // Moves the focus there as turning would, and shows it
    bool has_focus(const Component &one) const;         // Also under something that is open

    // The screen shows another page from now on, in the same stage. Call it before making that. The key of the lowest context
    // changes, so what was meant for the old page doesn't reach the new one: Operation::key. A stage that is never told takes it
    // for another page once nothing of the old one is left.
    void new_page();
    // What was made for this before doesn't count any more, as something in it is another one. Only its key changes
    void renew(const Component &in);
    // It has other places by now, or the same in another order. `now_at` says where the one is that had this number, or -1 if it is gone.
    // The dial stays on what it was on. If that is gone, it stays at the number and what was meant for the one before is refused
    void rearranged(Component &one, const std::function<int(int)> &now_at);

    // Those on it are told to others in the order in which they were made. For who made some between others: in the order of these, and what is in one goes with it
    void in_order(const std::vector<Component *> &all);

    // For components that cover others
    // What is held under it lets go with the next changed(), or in LVGL's next round, and so not before this is made
    uint32_t open_scope(lv_obj_t *root, const std::string &id, const std::string &owner, std::function<void()> close, bool can_leave = true);
    void opened_by(uint32_t key, Component &opener);    // It goes with that: once that is disabled, hidden or gone, this is shut
    void close_scope(uint32_t key);
    bool on_top(const Component &one) const;    // Not covered by something else
    bool usable(const Component &one) const;    // That, enabled and to be seen: a dial or a finger can do something there

    void tapped_beside();
    // Until this is told that somebody did again, nobody asked for what opens: it comes from elsewhere, such as from an agent. Then the first press after it only shows where the dial is, as that was
    // meant for what was there before. It goes by who caused it, and never by how long ago that was
    void nobody_asked(bool nobody) { _nobody_asked = nobody; }
    void changed();                             // Something can't be used any more, or is covered: what is held lets go, a finger there does nothing more, and what it opened is shut
    void aim();                                 // Puts the dial on the first control of what was just opened

private:
    friend class Component;
    struct Stop {
        Component *on;
        int stop;
        bool usable;            // Otherwise it is only here to know what is beside it
    };
    struct Scope {
        lv_obj_t *root;
        uint32_t key;
        std::function<void()> close;
        Component *focus = nullptr;
        int stop = 0;
        bool held = false;
        bool always = false;    // Held because there is nothing else, or by what keeps the dial
        bool opened = false;    // By a component, for its own use
        bool unasked = false;   // Nobody asked for it, and no press or turn came since
        Ref<Component> opener{};
    };
    Stage(lv_obj_t *root, const Theme &theme);
    ~Stage() override;
    static void on_event(lv_event_t *e);
    static void tell(void *self);
    static void beside(void *self);
    void collect(lv_obj_t *in, std::vector<Stop> &stops, bool usable = true) const;
    std::vector<Stop> stops_now() const;
    static int near(const std::vector<Stop> &stops, int from, int steps);
    int first_of(const std::vector<Stop> &stops) const;
    void settle();
    void renew(uint32_t key);
    bool nowhere_else() const;
    void add(Component *one);
    void remove(Component *one);
    void restyle();
    void note();
    void hold(bool held, bool anew = true);
    void release(Component *one);
    void close_unused();
    void wait();
    void reveal(Component *one, int stop);
    bool scroll(int steps);
    void redraw_focus();
    uint32_t scope_of(lv_obj_t *obj) const;

    lv_obj_t *_root;
    Theme _theme;
    Registry _registry;
    std::vector<Component *> _all;
    std::vector<Scope> _scopes;
    lv_timer_t *_let_go = nullptr;
    Component *_down = nullptr;         // What is held down
    Component *_touched = nullptr;      // What a finger is on
    Moment _moment;
    void push(bool down, Moment when);
    uint32_t _keys = 0;
    bool _shows_focus = false, _telling = false, _told_page = false, _nobody_asked = false;
    bool without_dial() const;          // There is none, and nobody uses keys now
    void by_keys();                     // Somebody does, or turns a dial
    lv_indev_t *_mouse = nullptr;
    bool _by_keys = false, _by_mouse = false;
    int _drawing = 0;                   // A component is being drawn. 1: as it is. 2: without a mark. 3: and as if it weren't held
};

// --- Layout -------------------------------------------------------------------------------------------------------

// A scrolling column over the whole stage. Rows are as wide as fits a round screen, the ends have room to come to the
// middle, and what leaves the screen fades.
struct PageOptions {
    std::string title{};
    int gap = -1;               // Between rows. -1: the theme's
    bool centered = false;      // For a few things: in the middle of the screen
    int height = 0;             // 0: the whole screen. Otherwise it is a sheet at its bottom
};

class Page final : public Component {
public:
    Page(lv_obj_t *parent, PageOptions options);
    lv_obj_t *content() const { return _column; }       // Put components in here
    void set_title(std::string title);
    void scroll_to(const Component &one, int stop, bool animated);
    bool scroll_by(int pixels);                         // False at the end
    void scroll_to_top();
    Part part() const override { return Part::Page; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void paint_after(Painter &p) override;
    void restyled() override;

private:
    void style();
    PageOptions _options;
    Inside _column;
};
Ref<Page> page(lv_obj_t *parent, PageOptions options = {});
Page *page_around(lv_obj_t *obj);

// Plain LVGL objects without any look. Their gap follows the theme only when they are made.
lv_obj_t *plain(lv_obj_t *parent);
void show_overflow(lv_obj_t *obj);                      // So that focus marks and shadows inside aren't cut at its edge
lv_obj_t *in_a_row(lv_obj_t *parent, int gap = -1);     // As wide as the parent, things centred, wrapping
lv_obj_t *in_a_column(lv_obj_t *parent, int gap = -1);

} // namespace arx
