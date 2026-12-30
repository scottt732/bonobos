#pragma once

#include "entry.hpp"
#include "measures.hpp"
#include "pickers.hpp"
#include "units.hpp"

// More to choose with: levels that open, two lists, tags, a list that narrows as somebody types, a number in several units, and a code to
// get in. units.hpp converts and needs no screen
namespace arx {

struct TreeNode {
    std::string id{};                       // Made from the label if left out
    std::string label{};
    std::string parent{};                   // The id of the one that it is in. Empty: it is at the top
    const Icon *icon = nullptr;
    std::string detail{};                   // At its end
};

struct TreeOptions {
    std::string label{};
    std::string id{};                       // "tree" without a label
    std::vector<TreeNode> nodes{};          // In order. One whose parent isn't there is left out, with all that is in it
    std::vector<std::string> open{};        // Ids of those that are open
    std::string chosen{};                   // Id
    int width = FILL;
    std::function<void(const std::string &id)> on_change{};             // Another one was picked
    std::function<void(const std::string &id, bool open)> on_open{};
    bool changed = false;                   // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Rows with levels. A press opens or closes one that has others in it, and picks one that has none. To others what can be picked is a list,
// and each that can be opened is a toggle, <id>-open-<its id>, so that nobody closes one by accident
class Tree final : public Component {
public:
    Tree(lv_obj_t *parent, TreeOptions options);
    const std::string &chosen() const { return _options.chosen; }
    void choose(const std::string &id);     // Doesn't call back, nor does the next. What it is in opens
    void set_open(const std::string &id, bool open);
    bool is_open(const std::string &id) const;
    // Others, or the same in another order. What is open, what is chosen and where the dial is stay, by their ids
    void set_nodes(std::vector<TreeNode> nodes);
    int stops() const override { return static_cast<int>(_rows.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    struct Shown {
        size_t node;
        int level;
        bool has_more;
    };
    void lay_out();                         // Finds the rows that are to be seen
    void rows_changed(const std::vector<std::string> &before);
    std::vector<std::string> shown_ids() const;
    const TreeNode *find(const std::string &id) const;
    void flip(const std::string &id, bool open);    // From a person
    void pick(const std::string &id);
    int pitch() const;
    TreeOptions _options;
    std::vector<Shown> _rows;
};
Ref<Tree> tree(lv_obj_t *parent, TreeOptions options);

struct TransferItem {
    std::string id{};
    std::string label{};
};

struct TransferListOptions {
    std::string label{};
    std::string id{};                       // "transfer" without a label
    std::vector<TransferItem> items{};
    std::vector<std::string> chosen{};      // Ids of those in the second list, in its order
    std::string available_label{};          // Over the first list. Left out: "Available"
    std::string chosen_label{};             // Over the second. Left out: "Chosen"
    int most = 0;                           // That can be chosen. 0: all
    int width = FILL;
    std::function<void(const std::vector<std::string> &chosen)> on_change{};
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Two lists below each other. A press moves an item to the other one, and the dial goes with it, so that another press takes it back. To
// others these are two lists, and selecting an item of one moves it to the other: who names it in the list that it has left gets a refusal
class TransferList final : public Component {
public:
    TransferList(lv_obj_t *parent, TransferListOptions options);
    const std::vector<std::string> &chosen() const { return _options.chosen; }
    void set_chosen(std::vector<std::string> ids);  // Doesn't call back. What isn't there is left out
    void set_items(std::vector<TransferItem> items);
    Reason refused() const override { return _refused; }
    int stops() const override { return static_cast<int>(_options.items.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void left() override { forgive(); }
    void stop_reached(int) override { forgive(); }
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-available -chosen"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    std::vector<size_t> order() const;      // The first list and then the second, as numbers of items
    int available() const { return stops() - static_cast<int>(_options.chosen.size()); }
    bool full() const { return _options.most > 0 && static_cast<int>(_options.chosen.size()) >= _options.most; }
    bool move(const std::string &id);       // From a person. False if there is no room
    void keep_what_is_there();
    void forgive();
    int pitch() const;
    int head() const;
    TransferListOptions _options;
    Reason _refused{};
};
Ref<TransferList> transfer_list(lv_obj_t *parent, TransferListOptions options);

struct TagFieldOptions {
    std::string label{};
    std::string id{};
    std::vector<std::string> tags{};
    int most = 0;                           // Tags. 0: any number
    int max_length = 0;                     // Letters of one. 0: 40
    int width = FILL;
    std::function<void(const std::vector<std::string> &tags)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Short texts that can be added and taken away, each once. A press on one takes it away, and one on the last place opens the keyboard for
// another. As a text they have commas between them. A keyboard that is really there types into the last place, and a comma or a press adds that
class TagField final : public Field, public Typing {
public:
    TagField(lv_obj_t *parent, TagFieldOptions options);
    const std::vector<std::string> &tags() const { return _options.tags; }
    std::string text() const;
    bool set_tags(std::vector<std::string> tags);   // Doesn't call back. False, and nothing changed, if they won't do
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    void hold_value(const std::string &text) override;
    void enter(const std::string &letter) override;
    void erase() override;                  // The last letter that was typed, or else the last tag
    void paste(const std::string &text) override;           // Adds all of them, or none
    int parts() const override { return static_cast<int>(_options.tags.size()) + 1; }
    bool is_empty() const override { return _options.tags.empty(); }
    Box stop_box(int stop) const override { return Field::stop_box(stop).inset(theme().metrics.tiny ? 0 : theme().px(4), theme().metrics.tiny ? 0 : theme().px(1)); }
    bool holds() const override { return false; }
    bool marks_focus() const override { return false; }
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-add -remove -tags"; }

protected:
    std::vector<Piece> pieces(bool open) const override;
    void change(int, int, int) override {}
    Reason why_it_wont() const override;
    bool empty_by_itself() const override { return true; }
    bool can_offer_none() const override { return false; }          // Each tag has a place that takes it away
    bool take(const std::string &text) override;    // All of them, in place of those that are there
    std::string said() const override { return text(); }
    bool has_note() const override { return true; }
    std::string note() const override;
    bool boxed() const override { return true; }
    int stop_radius(int stop) const override { return theme().control_radius(stop_box(stop).h); }
    Extent measure(int width) override;
    void paint_after(Painter &) override {}
    void tapped(int x, int y) override;
    Result perform(const std::string &id, const Operation &operation) override;

    std::string typed() const override { return _draft; }
    std::string typed_name() const override { return label(); }
    std::string typed_called() const override { return called(); }
    std::string typed_note() const override;
    bool typed_fine() const override;
    void take_key(const std::string &key, int &caret) override;
    bool take_typed(const std::string &text) override;
    void take_done() override;

private:
    void have(std::vector<std::string> tags);
    int longest() const { return _options.max_length > 0 ? _options.max_length : 40; }
    static std::vector<std::string> split(const std::string &text);
    const char *problem(const std::vector<std::string> &tags) const;
    bool put(std::vector<std::string> tags);        // From a person. False, and refused, if they won't do
    bool add_draft();
    void take_away(size_t index);
    std::vector<std::string> ids() const;
    TagFieldOptions _options;
    std::string _draft;                     // What is being typed
    Ref<Sheet> _sheet;
};
Ref<TagField> tag_field(lv_obj_t *parent, TagFieldOptions options);

struct ComboBoxOptions {
    std::string label{};
    std::string id{};
    std::vector<Choice> choices{};
    int chosen = -1;
    std::string hint = "Choose";            // While nothing is chosen
    int width = FILL;
    std::function<void(int)> on_change{};
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A select with more to choose from than anybody wants to turn through: its list has a field for text over it, and shows only what has that
// in it. When one is left, being done with the text picks it
class ComboBox final : public Opener {
public:
    ComboBox(lv_obj_t *parent, ComboBoxOptions options);
    int chosen() const { return _options.chosen; }
    void choose(int index);                 // Doesn't call back
    void set_choices(std::vector<Choice> choices);      // As for a select

protected:
    void opened(Chooser &chooser) override;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int count() const override { return static_cast<int>(_options.choices.size()); }
    ListItem option(int index) const override;
    void picked(int index) override;
    int chosen_option() const override { return _options.chosen; }
    int stop_radius(int) const override;

private:
    ComboBoxOptions _options;
};
Ref<ComboBox> combo_box(lv_obj_t *parent, ComboBoxOptions options);

struct StepperOptions {
    std::string label{};
    std::string id{};
    Maybe value = 0;                        // All in the first unit, whichever is shown. Nothing: nobody knows it. It is no 0 then, and shows as --
    float min = 0, max = 100;
    float step = 1;
    std::vector<Unit> units{};              // The first is the app's own, with factor 1. None: just a number
    std::string unit{};                     // The id of the one that is shown. Left out: the first
    int width = FILL;
    std::function<void(float value, const std::string &unit)> on_change{};      // The value in the first unit. Not a number while nobody knows it, as the unit can be changed all the same
    bool must_reach = false;                // A jump would do harm: the controls of others have to reach the value first
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A number between a minus and a plus, in a unit that can be changed. That converts what is shown and leaves the value as it is, so going to
// another unit and back changes nothing. By dial a press holds the number and the next one the unit
class Stepper final : public Component {
public:
    Stepper(lv_obj_t *parent, StepperOptions options);
    float value() const { return _options.value.value_or(_options.min); }       // The lowest one while nobody knows it
    bool known() const { return _options.value.has_value(); }
    float shown() const { return units::from_base(value(), unit_now()); }
    std::string unit() const { return _options.units.empty() ? std::string() : unit_now().id; }
    void set_value(float value);            // Doesn't call back, nor do the next
    void set_unknown();
    void set_must_reach(bool must);
    std::string reads() const override;     // While nobody knows the value
    bool set_unit(const std::string &id);   // False if there is none with this id
    int stops() const override { return 1; }
    Box stop_box(int) const override;
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
    void taken() override { _on_unit = false; }
    void turned(int steps) override;
    bool next_part() override;
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-unit"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    const Unit &unit_now() const;
    float step() const;
    bool nudge(int steps);                  // From a person. False if it is at its end
    bool put(float shown);
    void show_unit(int index);              // From a person
    std::string words() const;
    int head() const;
    int unit_width() const;
    StepperOptions _options;
    int _unit = 0;
    bool _on_unit = false;
};
Ref<Stepper> stepper(lv_obj_t *parent, StepperOptions options);

struct PinPadOptions {
    std::string label{};
    std::string id{};                       // "pin" without a label
    int digits = 4;
    int tries = 0;                          // After so many wrong ones it is locked until the app unlocks it. 0: never
    std::function<void(const std::string &code)> on_done{};
    std::function<void()> on_locked{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A code to get in. It looks like a keypad, but others get neither its keys nor what was entered, nor how much of it: only that it is there, and
// whether it is locked. How long it stays locked is for the app to say, as this counts tries and no time
class PinPad final : public Keypad {
public:
    PinPad(lv_obj_t *parent, PinPadOptions options);
    void wrong();                           // The app says so: it starts over, and one try is gone
    void right();                           // All tries are there again
    void unlock() { right(); }
    bool is_locked() const { return _tries > 0 && _wrong_ones >= _tries; }
    int tries_left() const { return _tries > 0 ? _tries - _wrong_ones : -1; }       // -1: as many as anybody likes
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    std::string says() const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int _tries, _wrong_ones = 0;
    std::function<void()> _on_locked;
};
Ref<PinPad> pin_pad(lv_obj_t *parent, PinPadOptions options);

} // namespace arx
