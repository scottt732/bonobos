#pragma once

#include "controls.hpp"

// Choosing one of many, and moving between things
namespace kit {

// Follows a finger that drags something in steps, and says where it comes to rest
class Fling {
public:
    void down(float at);
    float drag(int delta, int pitch, int count, bool loops);        // Where it is now. `delta` since down()
    float up(int count, bool loops) const;                          // Where it ends

private:
    float _start = 0, _at = 0, _speed = 0;
    int _last = 0;
    uint32_t _when = 0;
};

// --- Tabs, dots and pages -----------------------------------------------------------------------------------------

struct TabsOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    int width = FILL;
    std::function<void(int)> on_change{};
};

// Scrolls when there are more than fit
class Tabs final : public Choosing {
public:
    Tabs(lv_obj_t *parent, TabsOptions options);
    Box stop_box(int stop) const override;
    void stop_reached(int stop) override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void moved() override;
    bool touch(const Touch &touch) override;

private:
    void aim(int stop);
    std::vector<Box> _parts;
    int _whole = 0;
    float _from = 0;
    Tween _at, _scroll;
};
Ref<Tabs> tabs(lv_obj_t *parent, TabsOptions options);

// Which of a few pages this is
class Dots final : public Component {
public:
    Dots(lv_obj_t *parent, int count, int now);
    void set(int now);
    void set_count(int count);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    int _count;
    Tween _at;
};
Ref<Dots> dots(lv_obj_t *parent, int count, int now = 0);
void paint_dots(Painter &p, Box box, int count, float at, uint32_t behind);
int dots_height(const Theme &theme);

struct CarouselOptions {
    std::string label{};
    std::string id{};
    int width = FILL;
    int height = 0;
    std::function<void(int)> on_change{};
};

// Pages beside each other. Swipe, or press and turn.
class Carousel final : public Component {
public:
    Carousel(lv_obj_t *parent, CarouselOptions options);
    lv_obj_t *add_page(std::string label);      // Put things into what it returns
    int now() const { return _now; }
    void show(int page);
    int stops() const override { return 1; }
    Box stop_box(int) const override { return bounds().inset(theme().metrics.tiny ? 2 : theme().px(10)); }
    bool holds() const override { return true; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint_after(Painter &p) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    int reach() const override { return 0; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void scrolled();
    CarouselOptions _options;
    std::vector<std::string> _labels;
    int _now = 0;
};
Ref<Carousel> carousel(lv_obj_t *parent, CarouselOptions options);

// --- Lists --------------------------------------------------------------------------------------------------------

struct ListItem {
    std::string id{};               // Made from the label if left out
    std::string label{};
    std::string detail{};
    const Icon *icon = nullptr;
    Tone tone = Tone::Neutral;
    bool chosen = false;
};

struct ListOptions {
    std::string title{};
    std::string id{};
    int count = 0;
    std::function<ListItem(int)> item{};    // Asked for those that are drawn, so there can be thousands
    int focused = 0;
    std::function<void(int)> on_pick{};
};

// A list that fills the screen. It turns behind a window in the middle, where it is widest; a press picks what is
// in there, and a tap any other one.
class List final : public Component {
public:
    List(lv_obj_t *parent, ListOptions options);
    void set_count(int count);              // Also when items changed
    int now() const;
    void show(int index);
    int stops() const override { return _options.count > 0 ? 1 : 0; }
    bool holds() const override { return true; }
    bool keeps_dial() const override { return true; }
    bool marks_focus() const override { return true; }
    void turned(int steps) override;
    bool next_part() override;              // A press picks
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int reach() const override { return 0; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int pitch() const;
    void pick(int index);
    ListItem item(int index) const;
    ListOptions _options;
    Tween _at;
    Fling _fling;
};
Ref<List> list(lv_obj_t *parent, ListOptions options);
Ref<List> list(lv_obj_t *parent, std::string title, std::vector<ListItem> items, std::function<void(int)> on_pick);

struct WheelOptions {
    std::string label{};
    std::string id{};
    std::vector<std::string> items{};       // Or:
    int count = 0;
    std::function<std::string(int)> item{};
    int chosen = 0;
    int rows = 3;
    bool loops = false;
    int width = NATURAL;
    std::function<void(int)> on_change{};
};

class Wheel final : public Component {
public:
    Wheel(lv_obj_t *parent, WheelOptions options);
    int chosen() const { return _chosen; }
    void choose(int index);                 // Doesn't call back
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    std::string item(int index) const { return _options.item ? _options.item(index) : _options.items[static_cast<size_t>(index)]; }
    void put(float at);                     // Where it comes to rest: calls back if that is another one
    WheelOptions _options;
    int _chosen;
    Tween _at;
    Fling _fling;
};
Ref<Wheel> wheel(lv_obj_t *parent, WheelOptions options);
int wheel_pitch(const Theme &theme);
int around(int index, int count);           // 24 of 24 is 0, and -1 is 23
void paint_wheel(Painter &p, Box box, float at, int count, bool loops, const std::function<std::string(int)> &item, Align align, uint32_t behind);
void paint_window(Painter &p, Box box, uint32_t behind);        // Around what is chosen

// --- Things that open ---------------------------------------------------------------------------------------------

// A control that opens a list to choose from. To others it is an action with options.
class Opener : public Component {
public:
    void open();
    int stops() const override { return 1; }
    void activate(int) override { open(); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Opener(lv_obj_t *parent, std::string id, std::string label);
    Result perform(const std::string &id, const Operation &operation) override;
    virtual int count() const = 0;
    virtual ListItem option(int index) const = 0;
    virtual void picked(int index) = 0;
    virtual int chosen_option() const { return -1; }

    bool _radial = false;
};

struct SelectOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    std::string hint = "Choose";            // While nothing is chosen
    int width = FILL;
    std::function<void(int)> on_change{};
};

class Select final : public Opener {
public:
    Select(lv_obj_t *parent, SelectOptions options);
    int chosen() const { return _options.chosen; }
    void choose(int index);                 // Doesn't call back

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int count() const override { return static_cast<int>(_options.choices.size()); }
    ListItem option(int index) const override;
    void picked(int index) override;
    int chosen_option() const override { return _options.chosen; }
    int stop_radius(int) const override;

private:
    SelectOptions _options;
};
Ref<Select> select(lv_obj_t *parent, SelectOptions options);

struct MenuItem {
    std::string label{};
    const Icon *icon = nullptr;
    Tone tone = Tone::Neutral;
    std::function<void()> on_press{};
    std::string id{};
};

struct MenuOptions {
    std::string label{};
    std::string id{};
    const Icon *icon = nullptr;             // Alone it is a round button
    std::vector<MenuItem> items{};
    bool radial = false;                    // Up to eight items with icons, in a circle
    Variant variant = Variant::Soft;
    bool shows_label = true;
};

class Menu final : public Opener {
public:
    Menu(lv_obj_t *parent, MenuOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int count() const override { return static_cast<int>(_options.items.size()); }
    ListItem option(int index) const override;
    void picked(int index) override;

private:
    bool words() const { return _options.shows_label && !label().empty(); }
    MenuOptions _options;
};
Ref<Menu> menu(lv_obj_t *parent, MenuOptions options);

struct RadialOptions {
    std::string label{};                    // In the middle until something has the focus
    std::string id{};
    std::vector<ListItem> items{};
    int size = 0;                           // 0: the whole screen
    std::function<void(int)> on_pick{};
};

// A few things in a circle, where the dial goes around them
class Radial final : public Component {
public:
    Radial(lv_obj_t *parent, RadialOptions options);
    int stops() const override { return static_cast<int>(_options.items.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override { call(_options.on_pick, stop); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    RadialOptions _options;
};
Ref<Radial> radial(lv_obj_t *parent, RadialOptions options);

struct AccordionOptions {
    std::string label{};
    std::string id{};
    const Icon *icon = nullptr;
    std::string text{};                     // What it hides, unless content() gets something
    bool open = false;
    bool alone = true;                      // Closes the ones beside it
    std::function<void(bool)> on_change{};
};

class Accordion final : public Toggling {
public:
    Accordion(lv_obj_t *parent, AccordionOptions options);
    lv_obj_t *content();
    Box stop_box(int) const override;
    void activate(int) override;
    Part part() const override { return Part::Accordion; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    void tapped(int x, int y) override;
    void animated(const Tween &tween) override;

private:
    const Icon *_icon;
    std::string _text;
    std::vector<std::string> _lines;
    lv_obj_t *_content = nullptr;
    bool _alone;
};
Ref<Accordion> accordion(lv_obj_t *parent, AccordionOptions options);

} // namespace kit
