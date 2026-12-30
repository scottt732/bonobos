#pragma once

#include <optional>
#include "controls.hpp"
#include "measures.hpp"
#include "ranges.hpp"

// Lit pads, each off or on and with an amount: a matrix of what moves what, steps of a pattern, a set of lamps
namespace arx {

// What one and a grid of them share. A press, or a tap, switches one, and it keeps its amount. While it is held down, by the dial, a key or a finger, turning changes the amount, and then letting go
// of it doesn't switch it. So what a press was for follows from what was done meanwhile, and not from how long it took. A dial of its own for the amount goes to nudge()
class Celled : public Component {
public:
    void activate(int stop) override;
    bool held_down() const override { return true; }
    bool turns_while_down() const override { return true; }
    void pushed(bool down) override;
    void turned(int steps) override;
    int held_by_hand() const { return _down; }          // Which one, or -1
    // What the hand holds one for was something else, such as a fader that was moved meanwhile. Letting go of it neither switches nor presses it then
    void use_hold() { _used = _used || _down >= 0; }
    std::function<void()> owes() override;

protected:
    struct State {
        bool on = false;
        float amount = 0;
        bool kept = false;                              // The app says that it is held
        std::optional<uint32_t> color{};
    };
    struct Amounts {                                    // What others and a dial get of an amount
        bool two_sided = false;
        float step = 0.05f;
        std::vector<Mark> marks{};
        std::optional<float> reset_to{};
        std::string ending = "-amount";
    };
    Celled(lv_obj_t *parent, std::string id, std::string label, Amounts amounts, Tone tone);
    virtual std::function<void()> let_go_later(int) const { return {}; }        // tell_held(index, false) with nothing of this in it
    const std::string &amount_ending() const { return _amounts.ending; }
    virtual void tell_on(int index) = 0;                // A person did it, or another program
    virtual void tell_amount(int index) = 0;
    virtual void tell_held(int index, bool held) = 0;
    bool put_on(int index, bool on);                    // False if it is so already
    bool put_amount(int index, float amount);
    void say_amount(int index, float amount);           // By the app. While a hand holds this one its amount goes by the hand
    bool nudged(int index, int steps);                  // As far as it says, over marks as well
    void dialed(int index, int steps);                  // By a dial, which stops on a mark
    float fit(float amount) const;
    int count() const { return static_cast<int>(_cells.size()); }
    bool is_held(int index) const { return _down == index || _cells[static_cast<size_t>(index)].kept; }
    std::string words(int index) const;                 // "on, 40%", or "off, 40% kept"
    std::string percent(int index) const;               // Or the app's words for it, and "not known" where it has none for this one
    virtual const Says *amount_says(int) const { return nullptr; }      // The app's own
    std::optional<std::string> own_words(int index) const;
    void describe_one(std::vector<Affordance> &to, int index, const std::string &id, const std::string &amount_id, const std::string &label) const;
    Result operate_on(int index, const Operation &operation);
    Result operate_amount(int index, const Operation &operation);
    Box amount_box(Box box) const;                      // The bar for how much, along the lower edge
    void paint_one(Painter &p, Box box, int index, const std::string &label, bool with_amount = true) const;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override;

    std::vector<State> _cells;
    int _down = -1;                                     // The one that a hand holds

private:
    void let_up();                                      // It isn't held any more
    bool take(int index);                               // It is from now on. False if it is gone, or another one is held by now
    Amounts _amounts;
    Travel _way;
    Tone _tone;
    int _leaving = 0;                                   // The dial came to a mark in this direction
    bool _used = false;                                 // Its amount was changed while it was held
};

struct CellOptions {
    std::string label{};                    // In it
    std::string id{};                       // "cell" without a label
    bool on = false;
    float amount = 0;                       // From 0 to 1, or from -1 on. It is there also while the cell is off
    bool two_sided = false;                 // From -1 to 1
    float step = 0.05f;                     // Of the amount
    Tone tone = Tone::Primary;
    std::optional<uint32_t> color{};        // 0xRRGGBB, in place of the tone
    bool held = false;                      // Somebody keeps it, as the app says: with a button that holds for one hand, or from another device
    int size = 0;                           // How wide and high. 0: 84 pixels on a 466 pixel screen
    int width = NATURAL;                    // As `size`, unless it says something else
    int height = 0;                         // The same. 0: as `size`
    bool momentary = false;                 // It is only pressed: no switch and no amount. Lit while a hand has it. on_press comes when that lets go
    std::vector<Mark> amount_marks{};       // Amounts that matter: a dial stops on them
    Maybe amount_reset_to{};                // What the amount is put back to. Others get it
    std::string amount_ending = "-amount";  // After the id, for the amount
    std::function<void(bool on)> on_change{};
    std::function<void(float amount)> on_amount{};
    std::function<void(bool held)> on_hold{};           // A hand took it, or let go of it. Each that was told of ends, also if it is deleted meanwhile
    std::function<void()> on_press{};                   // One that is momentary was pressed, and its hold wasn't used for anything else
    Says amount_says{};                     // The app's own words for its amount: {{0.5, "-6 dB"}}, or a function. It is drawn as a bar, so they are for who hears it, and for others
    std::vector<DisabledPart> disabled_parts{};         // "on", "amount"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One of them. To others it is a toggle, <id>, that says whether it is held, and a range, <id>-amount. One that is momentary is an action that says whether it is held
class Cell final : public Celled {
public:
    Cell(lv_obj_t *parent, CellOptions options);
    bool on() const { return _cells[0].on; }
    float amount() const { return _cells[0].amount; }
    bool is_held() const { return Celled::is_held(0); }
    void set(bool on, float amount);                    // Doesn't call back
    void set_held(bool held);                           // As the option
    void nudge(int steps) { dialed(0, steps); }         // By a person at a dial for the amount. The focus stays where it is
    void reset_amount();                                // To `amount_reset_to`, as if a person did it
    void set_amount_says(Says says);
    int stops() const override { return 1; }
    std::optional<PartMark> part_mark(const std::string &part) const override;
    bool can_use(int) const override { return !off("on") || (!_options.momentary && !off("amount")); }         // `on` is what a press is for, so without it one that is momentary can't be pressed at all
    bool part_is_off(int) const override { return off("amount"); }
    void activate(int stop) override;
    bool turns_while_down() const override { return !_options.momentary && !off("amount"); }
    bool together() const override { return !_options.momentary; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _options.momentary ? "" : _options.amount_ending.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    Result perform(const std::string &id, const Operation &operation) override;
    void tell_on(int) override { call(_options.on_change, on()); }
    void tell_amount(int) override { call(_options.on_amount, amount()); }
    void tell_held(int, bool held) override { call(_options.on_hold, held); }
    std::function<void()> let_go_later(int) const override;
    const Says *amount_says(int) const override { return &_options.amount_says; }
    void parts_changed() override;

private:
    CellOptions _options;
};
Ref<Cell> cell(lv_obj_t *parent, CellOptions options);

// One of a grid, by the ids of its row and its column. One that nobody names is off, and its amount is 0
struct GridCell {
    std::string row{}, column{};
    bool on = false;
    float amount = 0;
    std::optional<uint32_t> color{};
    bool held = false;
};

struct CellGridOptions {
    std::string label{};
    std::string id{};                       // "grid" without a label
    std::vector<Choice> rows{};             // Their names, and ids made of them if left out. Short ones: the id of a cell has all three
    std::vector<Choice> columns{};
    std::vector<GridCell> cells{};
    bool two_sided = false;                 // Amounts from -1 to 1
    float step = 0.05f;
    Tone tone = Tone::Primary;
    int size = 0;                           // How wide and high a cell is at most. 0: 64 pixels on a 466 pixel screen
    int width = FILL;
    std::vector<Mark> amount_marks{};       // As those of a cell
    Maybe amount_reset_to{};
    std::string amount_ending = "-amount";
    std::function<void(const std::string &row, const std::string &column, bool on)> on_change{};
    std::function<void(const std::string &row, const std::string &column, float amount)> on_amount{};
    std::function<void(const std::string &row, const std::string &column, bool held)> on_hold{};
    bool changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Rows and columns of them. The dial goes from cell to cell, row by row. To others each is a toggle, <id>-<row>-<column>, and a range, the same with -amount
class CellGrid final : public Celled {
public:
    CellGrid(lv_obj_t *parent, CellGridOptions options);
    std::vector<GridCell> cells() const;                // Those that are on, held or have an amount
    void set_cells(const std::vector<GridCell> &cells); // All of them: one that isn't named is off. Doesn't call back
    void set_names(std::vector<Choice> rows, std::vector<Choice> columns);      // Each cell stays what it is, by its ids, and the dial stays on its own
    void nudge(const std::string &row, const std::string &column, int steps);   // By a person at a dial for the amounts
    int stops() const override { return static_cast<int>(_cells.size()); }
    bool together() const override { return true; }
    Box stop_box(int stop) const override;
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _endings.c_str(); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    Result perform(const std::string &id, const Operation &operation) override;
    void tell_on(int index) override { call(_options.on_change, row(index).id, column(index).id, _cells[static_cast<size_t>(index)].on); }
    void tell_amount(int index) override { call(_options.on_amount, row(index).id, column(index).id, _cells[static_cast<size_t>(index)].amount); }
    void tell_held(int index, bool held) override { call(_options.on_hold, row(index).id, column(index).id, held); }
    std::function<void()> let_go_later(int index) const override;

private:
    int across() const { return static_cast<int>(_options.columns.size()); }
    const Choice &row(int index) const { return _options.rows[static_cast<size_t>(index / across())]; }
    const Choice &column(int index) const { return _options.columns[static_cast<size_t>(index % across())]; }
    int find(const std::string &row, const std::string &column) const;          // -1 if there is none
    std::string name(int index) const;                  // "LFO, Cutoff"
    void name_them();
    int head() const;
    int over() const;                                   // The names of the columns
    int beside(int width) const;                        // Those of the rows
    Extent side(int width) const;                       // Of one cell
    CellGridOptions _options;
    std::vector<std::string> _ids;                      // Of the cells, and then of their amounts, without that of the grid
    std::string _endings;
};
Ref<CellGrid> cell_grid(lv_obj_t *parent, CellGridOptions options);

} // namespace arx
