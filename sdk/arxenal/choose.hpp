#pragma once

#include "controls.hpp"

// Choosing one of many, and moving between things
namespace arx {

// Follows a finger that drags something in steps. Where it is let go of says what is meant, and never how fast it went: the same way gives the same value
class Dragged {
public:
    void down(float at) { _start = at; }
    float to(int delta, int pitch, int count, bool loops) const;    // Where it is now. `delta` since down()

private:
    float _start = 0;
};
float nearest_row(float at, int count, bool loops);     // Where it comes to rest
float nearest_turn(float at, int index, int count);     // Of what goes around, the one of this index that is the least way from there

// --- Tabs, dots and pages -----------------------------------------------------------------------------------------

struct TabsOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    int width = FILL;
    std::function<void(int)> on_change{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Scrolls when there are more than fit
class Tabs final : public Choosing {
public:
    Tabs(lv_obj_t *parent, TabsOptions options);
    static constexpr int MOST = MOST_CHOICES;   // They move sideways
    // As of a segmented control: whether all of them are seen beside each other. If not they are whole all the same, and move sideways
    static bool fits(const TabsOptions &options, const Theme &theme, int width = 0);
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
    int chosen = 0;                 // The page it starts with, once that was added
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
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
    std::vector<std::string> _labels, _ids;     // The ids are those of the labels, or page-3
    int _now = 0;
    bool _showing = false;
};
Ref<Carousel> carousel(lv_obj_t *parent, CarouselOptions options);

// --- Lists --------------------------------------------------------------------------------------------------------

struct ListItem {
    std::string id{};               // Made from the label if left out, with a number if another one above has it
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
    // Asked for those that are drawn, so there can be thousands. Without ids of their own, all of them are asked for once when
    // somebody else wants to know, as each id has to be another one
    std::function<ListItem(int)> item{};
    int focused = 0;
    std::function<void(int)> on_pick{};
    std::function<void(int)> on_focus{};     // A person moved to another item, and didn't pick it
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A list that fills the screen. It turns behind a window in the middle, where it is widest; a press picks what is
// in there, and a tap any other one.
class List final : public Component {
public:
    static constexpr int MOST = 101;             // `most` in the catalogue's shown_as.json: a list with more isn't for it. It is given those around its focus
    List(lv_obj_t *parent, ListOptions options);
    // Also when items changed. It stays on its row, wherever that is now. If the row is gone it stays at its number, and what was
    // meant for the one before is refused: the key of its context changes
    void set_count(int count);
    void set_item(std::function<ListItem(int)> item) { _options.item = std::move(item); }      // Then set_count()
    // Leaves out what doesn't fit, until it is called with nothing. Asks for every item, now and with set_count(). now() and
    // show() count what is shown; on_pick gets the item's own number, as `item` does
    void show_only(std::function<bool(const ListItem &)> fits);
    int count() const { return _fits ? static_cast<int>(_shown.size()) : _options.count; }      // How many it shows
    int now() const;
    void show(int index);
    int stops() const override { return count() > 0 ? 1 : 0; }
    bool holds() const override { return true; }
    bool keeps_dial() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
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
    int own(int index) const { return _fits ? _shown[static_cast<size_t>(index)] : index; }     // Its number among all
    ListItem item_of(int index) const;
    void read_names() const;
    void tell_focus();                      // If a person moved it
    void sift(bool changed_items);
    ListOptions _options;
    std::function<bool(const ListItem &)> _fits;
    std::vector<int> _shown;
    mutable Names _names;                   // Read when somebody asks for ids
    Tween _at;
    Dragged _drag;
    std::string row_id(int own) const;
    void stay(bool changed_items);
    void arrived(int index);
    int _told;                              // Where the app knows it is
    int _row = -1;                          // Its own number, and its id when it came there
    std::string _row_id;
};
Ref<List> list(lv_obj_t *parent, ListOptions options);
Ref<List> list(lv_obj_t *parent, std::string title, std::vector<ListItem> items, std::function<void(int)> on_pick);

struct WheelOptions {
    std::string label{};
    std::string id{};
    std::vector<std::string> items{};       // Or:
    int count = 0;
    std::function<std::string(int)> item{};
    std::vector<std::string> ids{};         // Of the items, for others. Left out: made from their words. For words that are translated
    int chosen = 0;
    int rows = 3;
    bool loops = false;
    int width = NATURAL;
    std::function<void(int)> on_change{};
    std::string reset_to{};         // The id of the item that it is put back to: reset(). Others get it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Wheel final : public Component {
public:
    Wheel(lv_obj_t *parent, WheelOptions options);
    static constexpr int MOST = MOST_CHOICES;   // Of a choice. By itself it takes any number
    // As of a segmented control. Any number of items fits. Only a name that is wider than all of it doesn't, as that would be cut. It looks at the first 200, as the width of one that goes by its items does
    static bool fits(const WheelOptions &options, const Theme &theme, int width = 0);
    int chosen() const { return _chosen; }
    void choose(int index);                 // Doesn't call back
    void reset();                           // To `reset_to`, as if a person did it. Nothing if there is no such item
    // Others, or the same in another order. It stays on its value, by the id. If that is gone it stays at the number, as something is always
    // in the middle, and what was meant for the one before is refused. Neither calls back
    void set_items(std::vector<std::string> items, std::vector<std::string> ids = {});
    void set_count(int count);              // For `item`, also when it gives others
    void without_time() { _without_time = true; }       // As a part of something new: it stays held
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return !_without_time; }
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
    std::string item(int index) const { return _options.item ? _options.item(index) : static_cast<size_t>(index) < _options.items.size() ? _options.items[static_cast<size_t>(index)] : std::string(); }
    void put(float at);                     // Where it comes to rest: calls back if that is another one
    std::string id_of(int index) const;
    std::string base(int index) const;      // Before it gets a number
    void arrived();                         // Remembers what is in the middle
    mutable Names _names;
    WheelOptions _options;
    int _chosen;
    int _waits = -1;                        // Said before there was anything to choose from
    bool _without_time = false;
    std::string _chosen_id;
    Tween _at;
    Dragged _drag;
};
Ref<Wheel> wheel(lv_obj_t *parent, WheelOptions options);
int wheel_pitch(const Theme &theme);
int around(int index, int count);           // 24 of 24 is 0, and -1 is 23
void paint_wheel(Painter &p, Box box, float at, int count, bool loops, const std::function<std::string(int)> &item, Align align, uint32_t behind);
void paint_window(Painter &p, Box box, uint32_t behind);        // Around what is chosen

// --- Things that open ---------------------------------------------------------------------------------------------

// A control that opens a list to choose from. To others it is an action with options.
class Chooser;
class Opener : public Component {
public:
    void open();
    int stops() const override { return 1; }
    void activate(int) override { open(); }
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-options"; }

protected:
    Opener(lv_obj_t *parent, std::string id, std::string label);
    Result perform(const std::string &id, const Operation &operation) override;
    virtual int count() const = 0;
    virtual ListItem option(int index) const = 0;
    virtual void picked(int index) = 0;
    virtual int chosen_option() const { return -1; }
    void options_changed();                 // Also for the list that is open
    std::string _to_others{};               // What it is called to others, if that is more than what is drawn
    virtual void opened(Chooser &) {}       // For what else there is over the list

    bool _radial = false;

private:
    ListItem marked(int index) const;       // With a mark if it is chosen
    Ref<Chooser> _open;
};

// A box with a label, what is chosen or a hint, and at its end a mark that says what a press does
void paint_opener(Painter &p, Box box, int radius, const std::string &label, const std::string &value, bool some, const Icon *picture, const Icon &mark, uint8_t state, uint32_t behind);

struct SelectOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    std::string hint = "Choose";            // While nothing is chosen
    int width = FILL;
    std::function<void(int)> on_change{};
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Select final : public Opener {
public:
    Select(lv_obj_t *parent, SelectOptions options);
    int chosen() const { return _options.chosen; }
    void choose(int index);                 // Doesn't call back
    // As for a segmented control. Its list stays on its row if it is open, and closes if nothing is left
    void set_choices(std::vector<Choice> choices);
    void call_it(std::string to_others) { _to_others = std::move(to_others); }  // For one that is part of something, which is drawn beside it: "Timbre, x" where "x" is on it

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
    int _waits = -1;                        // Said before there was anything to choose from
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
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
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
    void relabeled() override;

private:
    bool words() const { return _options.shows_label && !_options.label.empty(); }
    MenuOptions _options;
};
Ref<Menu> menu(lv_obj_t *parent, MenuOptions options);

struct RadialOptions {
    std::string label{};                    // In the middle until something has the focus
    std::string id{};
    std::vector<ListItem> items{};
    int size = 0;                           // 0: the whole screen
    bool lets_through = false;  // A finger that comes down beside its items, in the middle of them or outside, isn't for it, but for what is behind: for who puts it into a scene of its own. The dial and others don't notice
    std::function<void(int)> on_pick{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A few things in a circle, where the dial goes around them
class Radial final : public Component {
public:
    Radial(lv_obj_t *parent, RadialOptions options);
    static constexpr int MOST = 8;             // `most` in the catalogue's shown_as.json: a list with more isn't for it, and it leaves those out
    void set_items(std::vector<ListItem> items);        // The dial stays on its item, by the id. If that is gone it stays at the number
    int stops() const override { return static_cast<int>(_options.items.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override { call(_options.on_pick, stop); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    bool is_drawn(int x, int y) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void trim();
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
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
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
    Inside _content;
    bool _alone;
};
Ref<Accordion> accordion(lv_obj_t *parent, AccordionOptions options);

} // namespace arx
