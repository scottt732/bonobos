#pragma once

#include "choose.hpp"
#include "display.hpp"

// Things over other things. All of them close with Stage::back(), and none of them has to be deleted.
namespace kit {

// What covers the screen while it is open. What is under it can't be used, and isn't offered to others.
class Overlay : public Component {
public:
    void close();
    void on_closed(std::function<void()> told) { _closed = std::move(told); }

protected:
    // `owner` is the affordance that opened it for its own use, or empty
    Overlay(Stage &stage, const std::string &id, const std::string &owner, bool can_leave);
    void place(lv_obj_t *panel, lv_align_t align, int y);       // Comes in from a little below
    Extent measure(int) override { return {theme().metrics.width, theme().metrics.height}; }
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    void animated(const Tween &) override;
    int reach() const override { return 0; }

    bool _opaque = false;

private:
    std::function<void()> _closed;
    uint32_t _key = 0;
    bool _can_leave, _closing = false;
    lv_obj_t *_panel = nullptr;
    lv_align_t _align = LV_ALIGN_CENTER;
    int _y = 0;
    Tween _enter;
};

struct DialogButton {
    std::string label{};
    Tone tone = Tone::Primary;
    std::function<void()> on_press{};       // The dialog is closed by then
    std::string id{};
};

struct DialogOptions {
    std::string title{};
    std::string text{};
    std::string id = "dialog";
    const Icon *icon = nullptr;
    Tone tone = Tone::Primary;              // Of the icon
    std::vector<DialogButton> buttons{};    // The last is the one to press, unless that is dangerous
    bool can_leave = true;                  // By a tap beside it, or back
};

class Dialog final : public Overlay {
public:
    Dialog(lv_obj_t *, Stage &stage, DialogOptions options);

protected:
    void restyled() override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;

private:
    int _disc = 0;                          // Its radius on a round screen
};
Ref<Dialog> dialog(Stage &stage, DialogOptions options);

struct SheetOptions {
    std::string title{};
    std::string id = "sheet";
    int height = 0;                         // 0: three quarters of the screen
};

// From the bottom, with room for controls
class Sheet final : public Overlay {
public:
    Sheet(lv_obj_t *, Stage &stage, SheetOptions options);
    lv_obj_t *content() const { return _page->content(); }

private:
    Ref<Page> _page;
};
Ref<Sheet> sheet(Stage &stage, SheetOptions options = {});

// A small card beside what it is about
class Popover final : public Overlay {
public:
    Popover(lv_obj_t *, Component &about, int width);
    lv_obj_t *content() const { return _card->content(); }

protected:
    void paint(Painter &) override {}

private:
    void move();
    lv_area_t _about = {};
    Ref<Card> _card;
};
Ref<Popover> popover(Component &about, int width = 0);

// The list that Select and Menu open
struct ChooserOptions {
    std::string id{};
    std::string owner{};
    ListOptions list{};
    bool radial = false;
};

class Chooser final : public Overlay {
public:
    Chooser(lv_obj_t *, Stage &stage, ChooserOptions options);
};
Ref<Chooser> chooser(Stage &stage, ChooserOptions options);

struct ToastOptions {
    std::string text{};
    const Icon *icon = nullptr;
    Tone tone = Tone::Neutral;
    std::string action{};                   // Such as "Undo"
    std::function<void()> on_action{};
    uint32_t ms = 3500;
};

// Says something, and goes away by itself. A new one takes the place of the last.
class Toast final : public Component {
public:
    Toast(lv_obj_t *parent, ToastOptions options);
    int stops() const override { return _options.action.empty() ? 0 : 1; }
    void activate(int) override;
    void describe(std::vector<Affordance> &to) const override;
    Part part() const override { return Part::Toast; }

protected:
    ~Toast() override;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    void animated(const Tween &) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void go();
    int icon_room() const;
    ToastOptions _options;
    std::vector<std::string> _lines;
    lv_timer_t *_timer;
    Tween _enter;
};
Ref<Toast> toast(Stage &stage, ToastOptions options);

// A few words about a control, for a moment
class Hint final : public Component {
public:
    Hint(lv_obj_t *parent, const Component &about, std::string text, uint32_t ms);

protected:
    ~Hint() override;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return theme().px(12); }

private:
    lv_area_t _about = {};
    bool _below = false;
    lv_timer_t *_timer;
};
Ref<Hint> hint(const Component &about, std::string text, uint32_t ms = 2500);

} // namespace kit
