#pragma once

#include "overlay.hpp"

// Two values at once, an order that can be changed, and the places of an app
namespace arx {

struct PadOptions {
    std::string label{};
    std::string id{};                       // "pad" without a label
    float x = 0, y = 0;                     // To the right, and up
    float min_x = -100, max_x = 100, min_y = -100, max_y = 100;
    float step = 1;
    std::string unit{};
    int size = 0;                           // How wide and high. 0: 240 pixels on a 466 pixel screen
    int width = FILL;
    std::function<void(float x, float y)> on_change{};
    std::vector<DisabledPart> disabled_parts{};         // "x", "y"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A square with a point that a finger drags: pan and tilt, a place, two parts of a sound. One dial sets one value after the other: a press holds x, the next one y,
// and another lets go. Where there are two, each has its own: nudge()
class Pad final : public Component {
public:
    Pad(lv_obj_t *parent, PadOptions options);
    float x() const { return _options.x; }
    float y() const { return _options.y; }
    void set(float x, float y);             // Doesn't call back
    void nudge(int x, int y) { nudged(x, y); }      // By a person at two dials: so many steps of each. The focus stays where it is
    int stops() const override { return 1; }
    Box stop_box(int) const override;
    bool holds() const override { return can_use(0); }
    bool can_use(int) const override { return can(false) || can(true); }
    bool lets_go_by_itself() const override { return false; }
    std::optional<PartMark> part_mark(const std::string &part) const override;
    void taken() override { _second = !can(false); }
    void turned(int steps) override { _second ? nudge(0, steps) : nudge(steps, 0); }
    bool next_part() override;
    void describe(std::vector<Affordance> &to) const override;      // Two ranges: <id>-x and <id>-y
    const char *id_endings() const override { return "-x -y"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_MIN(theme().card_radius(), theme().px(20)); }
    Result perform(const std::string &id, const Operation &operation) override;

    void parts_changed() override;
    bool part_is_off(int part) const override { return !can(part); }

private:
    bool can(bool second) const { return !off(second ? "y" : "x"); }
    void place(float x, float y);
    bool put(float x, float y);             // From a person. False if it is there already
    bool nudged(int x, int y);
    void go_to(int x, int y);
    int head() const;
    PadOptions _options;
    Travel _ways[2];
    lv_point_t puck() const;
    bool _second = false;
};
Ref<Pad> pad(lv_obj_t *parent, PadOptions options);

struct ReorderListOptions {
    std::string label{};
    std::string id{};                       // "order" without a label
    std::vector<Choice> items{};
    int width = FILL;
    std::function<void(const std::vector<std::string> &ids)> on_change{};       // In their order now
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Items in an order that a person changes: a press takes one, turning moves it, and the next press leaves it there. A finger drags it. Others move one a place up or
// down by its name: <id>-up and <id>-down. The dial goes with the item
class ReorderList final : public Component {
public:
    ReorderList(lv_obj_t *parent, ReorderListOptions options);
    std::vector<std::string> order() const;
    void set_items(std::vector<Choice> items);
    int stops() const override { return static_cast<int>(_options.items.size()); }
    Box stop_box(int stop) const override;
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-up -down"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    bool move(int from, int to);            // From a person
    int head() const;
    int pitch() const;
    ReorderListOptions _options;
    int _dragged = -1;
};
Ref<ReorderList> reorder_list(lv_obj_t *parent, ReorderListOptions options);

struct PagerOptions {
    std::string label{};                    // For who doesn't see it. Not drawn
    std::string id{};                       // "pager" without a label
    int page = 0;                           // From 0
    int count = 1;
    int width = FILL;
    std::function<void(int page)> on_change{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Earlier and later pages of something long, and which one it is. A press holds it, and turning goes through them. For others it is a range from 1 on, as it is written
class Pager final : public Component {
public:
    Pager(lv_obj_t *parent, PagerOptions options);
    int page() const { return _options.page; }
    void set(int page, int count);          // Doesn't call back
    int stops() const override { return _options.count > 1 ? 1 : 0; }
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
    void turned(int steps) override { put(_options.page + LV_CLAMP(-_options.count, steps, _options.count)); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    bool put(int page);
    PagerOptions _options;
};
Ref<Pager> pager(lv_obj_t *parent, PagerOptions options);

struct BottomBarOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};          // Three to five, each with an icon
    int chosen = 0;
    int width = FILL;
    std::function<void(int)> on_change{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// The few places of an app beside each other, each with its icon over its name. The app puts it at the bottom
class BottomBar final : public Choosing {
public:
    BottomBar(lv_obj_t *parent, BottomBarOptions options);
    static constexpr int MOST = 7;              // `most` in the catalogue's shown_as.json, as of a segmented control
    // As of a segmented control. On a tiny screen one with an icon has no words there, and fits
    static bool fits(const BottomBarOptions &options, const Theme &theme, int width = 0);
    Box stop_box(int stop) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override { return LV_MIN(theme().card_radius(), theme().px(16)); }
};
Ref<BottomBar> bottom_bar(lv_obj_t *parent, BottomBarOptions options);

enum class DrawerSide : uint8_t { Left, Right };

struct DrawerOptions {
    std::string title{};
    std::string id = "drawer";
    std::vector<Choice> choices{};
    int chosen = -1;                        // Where somebody is
    DrawerSide side = DrawerSide::Left;
    std::function<void(int)> on_change{};   // Somebody went to one. It closes then
    std::function<void()> on_closed{};
};

// The places of an app, from the side: more of them than a bottom bar has room for. On a round or a tiny screen it has all of that. Others get the list <id>-list
class Drawer final : public Overlay {
public:
    Drawer(lv_obj_t *, Stage &stage, DrawerOptions options);

protected:
    void restyled() override;

private:
    Inside _panel_obj;
};
Ref<Drawer> drawer(Stage &stage, DrawerOptions options);

} // namespace arx
