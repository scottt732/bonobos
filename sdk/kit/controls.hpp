#pragma once

#include "core.hpp"

// Buttons, switches and other small things to press
namespace kit {

// --- What several components share --------------------------------------------------------------------------------

// Something that is on or off
class Toggling : public Component {
public:
    bool on() const { return _on; }
    void set_on(bool on);           // Doesn't call back
    void flip();                    // As if someone pressed it
    void on_change(std::function<void(bool)> told) { _on_change = std::move(told); }       // For one that needs this component
    int stops() const override { return 1; }
    void activate(int) override { flip(); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Toggling(lv_obj_t *parent, std::string id, std::string label, bool on, std::function<void(bool)> on_change);
    Result perform(const std::string &id, const Operation &operation) override;
    float sway() const { return _sway.now(); }      // 0 off, 1 on, and between them on the way

private:
    std::function<void(bool)> _on_change;
    bool _on;
    Tween _sway;
};

struct Choice {
    std::string id{}, label{};
    const Icon *icon = nullptr;
};

// One of a few, all of them visible. Each can have the focus, and a press chooses it.
class Choosing : public Component {
public:
    int chosen() const { return _chosen; }          // -1 for none
    void choose(int index);                         // Doesn't call back
    void on_change(std::function<void(int)> told) { _on_change = std::move(told); }
    const std::vector<Choice> &choices() const { return _choices; }
    int stops() const override { return static_cast<int>(_choices.size()); }
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Choosing(lv_obj_t *parent, std::string id, std::string label, std::vector<Choice> choices, int chosen, std::function<void(int)> on_change);
    Result perform(const std::string &id, const Operation &operation) override;
    virtual void moved() { invalidate(); }          // Something else was chosen

    std::vector<Choice> _choices;

private:
    std::function<void(int)> _on_change;
    int _chosen;
};

// --- Buttons ------------------------------------------------------------------------------------------------------

struct ButtonOptions {
    std::string label{};            // Without one but with an icon it is a circle: then give it an id
    std::string id{};               // Made from the label if left out
    const Icon *icon = nullptr;
    Variant variant = Variant::Solid;
    Tone tone = Tone::Primary;
    Size size = Size::Medium;
    int width = NATURAL;
    bool primary = false;           // What a plain press should do, for xlinx
    std::function<void()> on_press{};
};

class Button final : public Component {
public:
    Button(lv_obj_t *parent, ButtonOptions options);
    void on_press(std::function<void()> told) { _options.on_press = std::move(told); }     // For one that needs this button
    void set_icon(const Icon *icon);
    void set_loading(bool loading);         // Turns, and can't be pressed
    bool loading() const { return _timer != nullptr; }
    int stops() const override { return loading() ? 0 : 1; }
    void activate(int) override { call(_options.on_press); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    ~Button() override;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    ButtonOptions _options;
    lv_timer_t *_timer = nullptr;
    float _turn = 0;
};
Ref<Button> button(lv_obj_t *parent, ButtonOptions options);
// The label is only for those who can't see the icon
Ref<Button> icon_button(lv_obj_t *parent, const Icon &icon, std::string label, std::function<void()> on_press, Variant variant = Variant::Soft,
                        Size size = Size::Medium);

// --- Choosing one -------------------------------------------------------------------------------------------------

struct SegmentedOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    Size size = Size::Medium;
    int width = NATURAL;
    std::function<void(int)> on_change{};
};

// A few choices in one bar. Also a group of buttons.
class Segmented final : public Choosing {
public:
    Segmented(lv_obj_t *parent, SegmentedOptions options);
    Box stop_box(int stop) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    void moved() override;

private:
    Size _size;
    Tween _at;
};
Ref<Segmented> segmented(lv_obj_t *parent, SegmentedOptions options);

struct RadioOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = 0;
    int width = FILL;
    std::function<void(int)> on_change{};
};

class Radio final : public Choosing {
public:
    Radio(lv_obj_t *parent, RadioOptions options);
    Box stop_box(int stop) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
};
Ref<Radio> radio(lv_obj_t *parent, RadioOptions options);

// --- On and off ---------------------------------------------------------------------------------------------------

struct SwitchOptions {
    std::string label{};            // Drawn to the left if there is one and `shows_label`
    std::string id{};
    bool on = false;
    bool shows_label = true;
    int width = NATURAL;
    std::function<void(bool)> on_change{};
};

class Switch final : public Toggling {
public:
    Switch(lv_obj_t *parent, SwitchOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;

private:
    bool _shows_label;
};
Ref<Switch> toggle(lv_obj_t *parent, SwitchOptions options);
Extent switch_size(const Theme &theme);
void paint_switch(Painter &p, Box box, float on, bool pressed);      // For rows

struct CheckboxOptions {
    std::string label{};
    std::string id{};
    bool on = false;
    int width = NATURAL;
    std::function<void(bool)> on_change{};
};

class Checkbox final : public Toggling {
public:
    Checkbox(lv_obj_t *parent, CheckboxOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
};
Ref<Checkbox> checkbox(lv_obj_t *parent, CheckboxOptions options);

struct ChipOptions {
    std::string label{};
    std::string id{};
    const Icon *icon = nullptr;
    bool on = false;
    std::function<void(bool)> on_change{};
};

// A small thing to switch on, such as a filter
class Chip final : public Toggling {
public:
    Chip(lv_obj_t *parent, ChipOptions options);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;

private:
    const Icon *_icon;
};
Ref<Chip> chip(lv_obj_t *parent, ChipOptions options);

} // namespace kit
