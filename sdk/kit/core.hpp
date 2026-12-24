#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "paint.hpp"
#include "semantics.hpp"
#include "theme.hpp"

// What all components share: how long they live, how the dial finds them, and how they are drawn
namespace kit {

class Component;
class Page;
class Stage;

// Something that LVGL may delete at any moment, also while it is being used. It goes away with its LVGL object, and
// waits until calls into it have returned.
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
        Alive &_one;
    };

private:
    friend class AnyRef;
    struct Life {
        int refs;
        bool alive;
    };
    Life *_life;
    int _calls = 0;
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

constexpr int NATURAL = 0;      // As wide as what is in it
constexpr int FILL = -1;        // As wide as what it is in

struct Extent {
    int w, h;
};

enum class Part : uint8_t { Other, Page, Row, Accordion, Toast };       // For those that have to know each other

struct Touch {
    enum Phase : uint8_t { Down, Drag, Up, Cancel } phase;
    int x, y;                   // In the component
    int dx, dy;                 // Since Down
};

class Component : public Alive, public Source {
public:
    lv_obj_t *obj() const { return _obj; }      // For LVGL's layouts. nullptr once it is gone
    Stage *stage() const { return _stage; }
    const std::string &id() const { return _id; }
    const std::string &label() const { return _label; }
    void set_label(std::string label);
    void name(std::string label) { _label = std::move(label); }     // For what shows no text, such as an icon
    bool enabled() const { return _enabled; }
    void set_enabled(bool enabled);
    void set_hidden(bool hidden);
    void set_width(int width);                  // Pixels, NATURAL or FILL
    void remove();                              // Deletes the object, and with it this

    // The dial. A component has stops, places that can have the focus: a button one, five radio buttons five.
    virtual int stops() const { return 0; }
    virtual Box stop_box(int) const { return bounds(); }
    virtual bool holds() const { return false; }        // A press keeps the dial on it, and turning changes it
    virtual void activate(int) {}                       // A press, or a tap, on a stop
    virtual void turned(int) {}                         // While it holds the dial
    virtual bool next_part() { return false; }          // A press while it holds the dial: true if there is more to set
    virtual bool keeps_dial() const { return false; }   // It is all there is for the dial, so it never lets go
    virtual bool marks_focus() const { return false; }  // It draws its own mark
    virtual void stop_reached(int) {}                   // The focus came to one of its stops

    void describe(std::vector<Affordance> &) const override {}
    Result operate(const std::string &id, const Operation &operation) final;
    bool offered() const override;
    static Component *of(lv_obj_t *obj);                // nullptr for objects that aren't ours
    virtual Part part() const { return Part::Other; }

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

    // What they use
    const Theme &theme() const;
    uint32_t behind() const;                            // The colour of what it is on
    Box bounds() const { return {0, 0, _width, _height}; }
    int focused_stop() const;                           // -1 without the focus
    bool held() const;
    uint8_t state() const;                              // Without FOCUSED and HELD for components with several stops
    int pressed_stop() const { return _pressed_stop; }
    void invalidate();
    void invalidate(Box box);
    void resize();                                      // What is in it changed
    void changed();                                     // What it says about itself changed
    void set_touchable(bool touchable);
    Affordance about(Kind kind) const;                  // Id, label and enabled are filled in

    template <class... Args, class... Given> void call(const std::function<void(Args...)> &callback, Given &&...given)
    {
        if (callback) {
            const Busy busy(*this);
            callback(std::forward<Given>(given)...);    // May delete anything, even this component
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
    void begin(int width);

    lv_obj_t *_obj = nullptr;
    Stage *_stage = nullptr;
    std::string _id, _label;
    int _wanted_width = NATURAL;
    int _width = 0, _height = 0;
    bool _enabled = true, _touchable = false, _pressed = false, _dragging = false, _measuring = true;
    int _pressed_stop = -1;
    lv_point_t _down = {};
};

template <class T, class... Args> Ref<T> make(lv_obj_t *parent, Args &&...args)
{
    T *one = new T(parent, std::forward<Args>(args)...);
    one->begin(one->_wanted_width);
    return Ref<T>(one);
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
    //  - Pressing something with a value holds it: then turning changes the value, until the next press, a tap beside
    //    it, back(), or 8 seconds without a turn. If it is the only control on the screen, it is always held.
    //  - A tap on a control is the same as moving the focus there and pressing.
    //  - A tap beside all controls is a press, but only while the mark shows what it is for. This is for dials that
    //    can't be pressed.
    void turn(int steps);
    void press();
    bool back();                                // Lets go, or closes what is open. False if there is nothing to go back from

    Component *focused() const { return _scopes.back().focus; }
    int focused_stop() const { return _scopes.back().stop; }
    bool held() const { return _scopes.back().held; }
    bool shows_focus() const { return _shows_focus; }
    void focus(Component *on, int stop = 0, bool hold = false);
    void let_go();
    void turn_to(Component *on, int stop);      // Moves the focus there as turning would, and shows it

    // For components that cover others
    uint32_t open_scope(lv_obj_t *root, const std::string &id, const std::string &owner, std::function<void()> close);
    void close_scope(uint32_t key);
    bool on_top(const Component &one) const;    // Not covered by something else

    void tapped_beside();
    void changed();
    void aim();                                 // Puts the dial on the first control of what was just opened

private:
    friend class Component;
    struct Stop {
        Component *on;
        int stop;
    };
    struct Scope {
        lv_obj_t *root;
        uint32_t key;
        std::function<void()> close;
        Component *focus = nullptr;
        int stop = 0;
        bool held = false;
    };
    Stage(lv_obj_t *root, const Theme &theme);
    ~Stage() override;
    static void on_event(lv_event_t *e);
    static void tell(void *self);
    void collect(lv_obj_t *in, std::vector<Stop> &stops) const;
    void add(Component *one);
    void remove(Component *one);
    void restyle();
    void hold(bool held);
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
    uint32_t _keys = 0;
    bool _shows_focus = false, _telling = false;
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
    lv_obj_t *_column;
};
Ref<Page> page(lv_obj_t *parent, PageOptions options = {});
Page *page_around(lv_obj_t *obj);

// Plain LVGL objects without any look. Their gap follows the theme only when they are made.
lv_obj_t *plain(lv_obj_t *parent);
void show_overflow(lv_obj_t *obj);                      // So that focus marks and shadows inside aren't cut at its edge
lv_obj_t *in_a_row(lv_obj_t *parent, int gap = -1);     // As wide as the parent, things centred, wrapping
lv_obj_t *in_a_column(lv_obj_t *parent, int gap = -1);

} // namespace kit
