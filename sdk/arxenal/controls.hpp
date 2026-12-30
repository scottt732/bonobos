#pragma once

#include "core.hpp"

// Buttons, switches and other small things to press
namespace arx {

// --- What several components share --------------------------------------------------------------------------------

// What others may do with something to press, and with something that is on or off. Done if it is fine
Result press_only(const Operation &operation);
Result switch_only(const Operation &operation, bool &on);
// Where among these the one of the others is that has this number, or -1
template <class T> int same_in(const std::vector<T> &now, const std::vector<T> &before, int index)
{
    for (size_t i = 0; index >= 0 && index < static_cast<int>(before.size()) && i < now.size(); i++) {
        if (now[i].id == before[static_cast<size_t>(index)].id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}
int moved_by(int now, const Operation &operation, int count);      // Where Move or Focus leads to, or -1 if there is no such place

// Something that is on or off
class Toggling : public Component {
public:
    bool on() const { return _on; }         // False as well while nobody knows it
    bool known() const { return _known; }
    void set_on(bool on);           // Doesn't call back
    void flip();                    // As if someone pressed it. While nobody knows how it is that does nothing, as nothing says what the other way is
    void on_change(std::function<void(bool)> told) { _on_change = std::move(told); }       // For one that needs this component
    int stops() const override { return 1; }
    void activate(int) override { flip(); }
    void reset();                   // To `reset_to`, as if a person did it. Nothing if nobody said that
    void describe(std::vector<Affordance> &to) const override;

protected:
    void said(std::optional<bool> reset_to, bool passing) { _reset_to = reset_to, _passing = passing; }
    Toggling(lv_obj_t *parent, std::string id, std::string label, bool on, std::function<void(bool)> on_change);
    void forget();                  // Nobody knows how it is, until somebody says it. For those that have a picture for that
    void land(bool on);             // From a person: calls back
    Result perform(const std::string &id, const Operation &operation) override;
    float sway() const { return _sway.now(); }      // 0 off, 1 on, and between them on the way

private:
    std::function<void(bool)> _on_change;
    bool _on, _passing = false, _known = true;
    std::optional<bool> _reset_to{};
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
    // Others, or the same in another order. What is chosen and where the dial is stay, by their ids. If what was chosen is gone, none is:
    // nobody chose what is in its place. Doesn't call back
    void set_choices(std::vector<Choice> choices);
    void reset();                                   // To `reset_to`, as if a person did it. Nothing if there is no such choice
    int stops() const override { return static_cast<int>(_choices.size()); }
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Choosing(lv_obj_t *parent, std::string id, std::string label, std::vector<Choice> choices, int chosen, std::function<void(int)> on_change);
    Result perform(const std::string &id, const Operation &operation) override;
    virtual void moved() { invalidate(); }          // Something else was chosen
    virtual bool sets_one() const { return true; }  // To others: a choice, and not only a list to go through
    void said(std::string reset_to) { _reset_to = std::move(reset_to); }
    int now() const;                                // Where the dial is, or else what is chosen. -1 for neither

    std::vector<Choice> _choices;

private:
    std::function<void(int)> _on_change;
    int _chosen;
    int _waits;             // Said before there was anything to choose from, or -1
    std::string _reset_to{};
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
    bool loading = false;           // Busy from the start: set_loading()
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Button final : public Component {
public:
    Button(lv_obj_t *parent, ButtonOptions options);
    void on_press(std::function<void()> told) { _options.on_press = std::move(told); }     // For one that needs this button
    void set_icon(const Icon *icon);
    void set_loading(bool loading);         // Turns, and a press does nothing. The dial stays on it
    bool loading() const { return _timer != nullptr; }
    int stops() const override { return 1; }
    void activate(int) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    ~Button() override;
    Extent measure(int width) override;
    void relabeled() override { _options.label = label(); }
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
    std::string reset_to{};         // The id of the choice that it is put back to: reset(). Others get it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A few choices in one bar. Also a group of buttons.
class Segmented final : public Choosing {
public:
    Segmented(lv_obj_t *parent, SegmentedOptions options);
    static constexpr int MOST = 7;              // `most` in the catalogue's shown_as.json: on a round screen of 240 pixels each of so many is still as wide as a finger needs
    // Whether every name is seen whole in one that is so wide, by the skin, the font and the sizes of this theme, which is stage->theme(). It goes by what paint() and measure() go by, and makes nothing. 0: as wide as a column. With false a device shows something else, such as a plain row
    static bool fits(const SegmentedOptions &options, const Theme &theme, int width = 0);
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
    std::string reset_to{};         // The id of the choice that it is put back to: reset(). Others get it
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Radio final : public Choosing {
public:
    Radio(lv_obj_t *parent, RadioOptions options);
    static constexpr int MOST = MOST_CHOICES;   // Each has a row of its own, and a page scrolls
    // As of a segmented control. `height`: what there is of that, for one that has to be seen as a whole. 0: it may be as high as it likes
    static bool fits(const RadioOptions &options, const Theme &theme, int width = 0, int height = 0);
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
    std::optional<bool> on = false;         // Nothing: nobody knows it. It is neither on nor off then, and shows as --
    bool shows_label = true;
    int width = NATURAL;
    std::function<void(bool)> on_change{};
    std::optional<bool> reset_to{};         // How it begins, or is put back to: reset(). Others get it
    bool passing = false;           // Of the moment, for others: who keeps how a page is leaves it out
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Switch final : public Toggling {
public:
    Switch(lv_obj_t *parent, SwitchOptions options);
    void set_unknown() { forget(); }        // Nobody knows any more whether it is on. Doesn't call back
    std::string reads() const override;     // While that is so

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
    std::optional<bool> reset_to{};         // How it begins, or is put back to: reset(). Others get it
    bool passing = false;           // Of the moment, for others: who keeps how a page is leaves it out
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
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
    int width = NATURAL;
    std::function<void(bool)> on_change{};
    std::optional<bool> reset_to{};         // How it begins, or is put back to: reset(). Others get it
    bool passing = false;           // Of the moment, for others: who keeps how a page is leaves it out
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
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

} // namespace arx
