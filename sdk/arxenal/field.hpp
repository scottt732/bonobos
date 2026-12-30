#pragma once

#include <optional>
#include "core.hpp"
#include "reasons.hpp"

// What a field is made of parts with: addresses, colours, letters
namespace arx {

// A number that a field has. Or none, where the field allows that: for a program that is the empty text, also here. Or nobody knows it, which is neither
class FieldNumber {
public:
    constexpr FieldNumber() = default;                              // Nobody knows it
    constexpr FieldNumber(int number) : _number(number), _known(true) {}
    constexpr FieldNumber(std::nullopt_t) {}
    static constexpr FieldNumber none() { FieldNumber one; return one._known = one._none = true, one; }
    constexpr operator int() const { return _number; }              // 0 while there is none. Who allows that asks is_empty() first
    constexpr bool known() const { return _known; }
    constexpr bool is_empty() const { return _none; }
    constexpr bool is_number() const { return _known && !_none; }
    constexpr bool is(const FieldNumber &other) const { return _number == other._number && _known == other._known && _none == other._none; }
    std::string text() const { return is_number() ? std::to_string(_number) : std::string(); }

private:
    int _number = 0;
    bool _known = false, _none = false;
};

// What fields made of parts share: a label, and a box with parts in it. Turning goes from part to part and on to the next
// component. A press holds a part, and turning then changes it: what is past its end starts over. The next press, a tap
// beside it or back() lets go, and nothing else does. By touch: a tap holds a part, then dragging up and down turns it.
class Field : public Component {
public:
    bool is_valid() const { return !why_not(); }
    Reason why_not() const;                                         // Why it won't do as it is. Empty if it will
    virtual Reason why_not(const std::string &text) const = 0;      // Why this isn't a value for it
    // What the app says is in it, as if it had begun with this. One that isn't valid is in it all the same where the field can show it, and it
    // says so; what it can't show leaves what was there. set_value() refuses both. Neither calls back
    virtual void hold_value(const std::string &text) = 0;
    // Three things can be so: there is a value, there is none, or nobody knows. None is the empty text, a value like any other where the field allows it. What nobody knows shows as --, isn't valid and is never told as none
    bool known() const { return _known; }
    virtual bool is_empty() const { return _known && _none; }       // There is none, and that is known
    void set_unknown();                                             // Nobody knows it any more. Doesn't call back
    virtual void clear();                                           // There is none, where that can be so. Doesn't call back
    // The word for that: `allow_empty`. True: there may be none, and at the end of the box is a place that says so at once. False: there may not. Nothing said goes by the kind of field, and by `required`
    std::optional<bool> allows_empty() const { return _allow_empty; }
    void set_allow_empty(std::optional<bool> allow);
    bool may_be_empty() const { return !_required && _allow_empty.value_or(empty_by_itself()); }
    void allow_and_require(std::optional<bool> allow, bool required);        // As it is made
    // From a keyboard that is really there: a letter, what takes one away, and a text that comes all at once. They go to the part that the
    // dial is on, or to the first one, which is held then. A part that is full goes on to the next one by itself. As if someone turned:
    // on_change is called. What a part has no use for is left out
    virtual void enter(const std::string &letter);
    virtual void erase();
    // Taken whole or not at all, without the spaces around it. If it isn't a value nothing changes and nothing is called back, and refused()
    // says why, across from the label too, until something else happens here: a letter, a turn, another value, or the focus goes elsewhere
    virtual void paste(const std::string &text);
    // Enter on that keyboard: a person is done with it. Told if what is in it will do, whether or not it is another, and what is held lets go. For those with an `on_done`. For the others, and while nothing is held, Enter is a press: Stage::enter()
    bool enter_key() override;
    Reason refused() const override { return _refused; }
    virtual std::string aside_words() const;                                // Across from its label: what is wrong, what it is elsewhere, or what follows from it
    // What a form knows about it, besides what it knows about everything with a value. Doesn't call back
    bool required() const { return _required; }                     // It has to have something in it
    void set_required(bool required);
    const std::string &now() const { return now_elsewhere(); }
    int stops() const final { return parts_there() + (has_none_place() ? 1 : 0); }
    virtual int parts() const = 0;                                  // Places of the dial in its value. While nobody knows that it has one
    Box stop_box(int stop) const override;
    bool holds() const override { return !on_none(); }
    void activate(int stop) override;                               // The place for none
    void turned(int steps) override;
    bool next_part() override;
    bool lets_go_by_itself() const override { return false; }       // Someone may be reading it off a box
    void taken() override;
    void left() override { forgive(); }
    void come_to() override { _begun.at(what_is_in_it()); }
    void gone_from() override;                                      // Done with, if a person changed it and it will do
    void stop_reached(int) override { typed_anew(); forgive(); }
    bool marks_focus() const override { return true; }
    bool typed_into() const override { return true; }
    void describe(std::vector<Affordance> &to) const override;      // An action with the whole text, and the parts that are numbers

protected:
    struct Piece {
        std::string text{};
        int first = 0, count = 0;       // The parts it stands for. None: it only separates
        int digits = 0;                 // Room for so many, so that nothing moves while it is turned
        bool hex = false, faint = false;
        int pad = -1;                   // Beside it. -1: as much as usual
        const Icon *icon = nullptr;     // After its text
        bool has(int part) const { return part >= first && part < first + count; }
    };
    std::string called() const;         // Its label, or the word for what it is
    // `what` is the id of the word that it is called to others if it has no label
    Field(lv_obj_t *parent, std::string id, std::string label, const char *what, int width);

    virtual Reason why_it_wont() const { return {}; }               // Of a value that is there
    virtual bool empty_by_itself() const { return false; }          // Whether there may be none where nobody says anything about it
    virtual bool can_offer_none() const { return true; }            // It has a place for it
    virtual void begin_again() {}                                   // To what it begins with where it was given nothing, without telling: what a hand goes on from
    bool can_have_none() const { return _required || _allow_empty.value_or(empty_by_itself()); }      // It can show it, also if it won't do then
    bool has_value() const { return _known && !is_empty(); }
    void begins(bool known, bool none) { _known = known, _none = known && none; }         // As a constructor finds it in the options
    virtual void has_one() { _known = true, _none = false; }                // Each time that a value is put in, before changed()
    void has_none();                                                // And where none is
    bool says_none(const std::string &text) { return text.empty() && may_be_empty() ? has_none(), true : false; }        // For set_value(): none is what was meant, and is so now
    Reason no_value() const { return may_be_empty() ? Reason{} : because("required"); }
    bool on_none() const { return has_none_place() && stage()->focused() == this && stage()->focused_stop() == parts_there(); }
    bool tapped_none(int x, int y);                                 // True if a finger was on that place

    virtual std::vector<Piece> pieces(bool open) const = 0;         // Open: with all its parts, as while it is held
    virtual void change(int part, int steps, int place) = 0;        // From a person. `place`: a digit of it, or -1 for all
    virtual bool take(const std::string &text) = 0;                 // From a person, all at once. False, and nothing changed, if invalid
    virtual std::string said() const { return {}; }                 // For others
    // For one that says when somebody is done with it: what is in it, as text, and that it calls back with that. Without these two nobody is told
    virtual bool ends() const { return false; }
    virtual std::string in_it() const { return {}; }
    virtual void tell_done() {}
    virtual void say_done();
    // Whether the app has put something else into it since then, while it was being told: that is its own, and nobody is done with it
    void ask_again() { _answered = false; }
    bool has_answered() const { return _answered; }
    void answered(bool other) { _answered = _answered || (other && telling()); }
    // While this is there what changes is changed by a person here, or by somebody else in their place, and not by the app
    class ByHand {
    public:
        explicit ByHand(Field &field) : _field(&field) { field._by_hand++; }
        ~ByHand()
        {
            if (_field) {
                _field->_by_hand--;
            }
        }
        ByHand(const ByHand &) = delete;
        ByHand &operator=(const ByHand &) = delete;

    private:
        Ref<Field> _field;
    };
    virtual std::string note() const { return {}; }                 // Across from the label
    virtual bool has_note() const { return false; }                 // There may be one, so it gets its room
    virtual bool breaks() const { return false; }                   // Into more than one row
    virtual bool keeps_rows() const { return false; }               // Its parts stay in the row of row_of() also while it isn't held
    virtual bool scrolls() const { return false; }                  // Has any number of parts, so not all of them may be in view
    virtual int aside() const { return 0; }                         // Room at the left end of the box, for something beside the parts
    virtual void paint_aside(Painter &, Box, uint32_t) {}           // In there. The last is the colour behind it
    virtual int beyond() const { return 0; }                        // The same at the right end
    virtual void paint_beyond(Painter &, Box, uint32_t) {}
    Box beyond_box() const;
    virtual bool boxed() const { return false; }                    // Each part has a box of its own
    virtual int row_of(int part, int rows) const { return part * rows / 8; }
    virtual int places(int) const { return 0; }                     // Digits of this part that a press goes through
    // What is typed. `run`: all that was typed into this part since it was reached
    enum class Typed : uint8_t { More, Full, Refused };             // There may be more, it is full, or this is nothing for it
    virtual Typed enter_part(int, const std::string &) { return Typed::Refused; }
    virtual int goes_to(char, int) const { return -1; }             // The part that a separator goes on to, or -1 if this isn't one
    virtual bool take_whole(const std::string &) { return false; }  // All that was typed is a value by itself, though not part by part: "fe80::1"
    virtual void enter_letter(const std::string &letter);
    virtual bool is_blank(int) const { return false; }              // There can be nothing in a part, and that is so
    virtual void empty_part(int part) { enter_part(part, "0"); }
    virtual void ended() {}                                         // The last part is full
    const std::string &run() const { return _run; }
    bool can_type() const;
    static std::string without_spaces(const std::string &text);     // Those around it
    void refuse(Reason why);                                        // What was pasted
    void forgive();
    void changed() override
    {
        Component::changed();
        stay_in();
        forgive();
        const std::string now = what_is_in_it();
        answered(now != _begun.now());
        _begun.is(now, _by_hand > 0 && !telling());
    }
    void go_to(int part);                                           // Holds another one
    static Typed typed_number(const std::string &run, int most, int &to);       // Full once no digit fits after it
    static Typed typed_hex(const std::string &run, int digits, int &to);

    // A part as a number: value, min and max, and in `unit` what its id has after the field's
    virtual bool number_of(int, Affordance &) const { return false; }
    virtual std::string part_name(int part, const std::string &ending) const;       // What others get for it after the label. `ending` is that `unit`

    int dialed() const;                                             // The part that the dial is on
    void say(Affordance &one) const;                                // What a form knows about it
    void describe_number(std::vector<Affordance> &to, int value, int min, int max, const std::string &now) const;
    Result take_whole_text(const std::string &text);
    Result perform_number(const Operation &operation, int value, int min, int max);

    Extent measure(int width) override;
    Extent measure_wrapped(int width);                              // For parts that follow each other into as many rows as they need
    void paint(Painter &p) override;
    void paint_head(Painter &p, int top);                           // Its label, and what is said across from it, in the first `top` pixels
    void paint_after(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override;
    bool says_now() const override { return true; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    struct Cell {
        Piece piece;
        Box box;
        bool seen = true;
    };
    std::vector<Cell> cells() const;
    bool has_none_place() const { return none_room() && !(_known && is_empty()); }
    int parts_there() const { return _known ? parts() : 1; }
    int none_room() const;
    Box none_box() const;
    std::string what_is_in_it() const { return _known ? in_it() : std::string("\0", 1); }        // Nobody knows it, which is another thing than none
    Box mark() const;
    Look around() const;
    int head() const;
    void fit(int room);
    int width_of(const Piece &piece, const Face &face) const;
    const char *_what;
    const Face *_face = nullptr;
    int _rows = 1, _dragged = 0;
    bool _required = false, _known = true, _none = false;
    std::optional<bool> _allow_empty{};
    int _place = 0;                     // The digit that turning changes, where a part has several places
    void typed_anew();
    void stay_in();                     // The dial isn't on a place that is gone
    std::string _run, _typed;           // Into this part, and all of it whatever became of it
    Reason _refused{};
    bool _cleared = false;              // There is nothing in this part to take away any more
    Begun _begun;
    bool _answered = false;             // The app put something else into it while it was told
    int _by_hand = 0;
};

template <class Options, class = void> struct HasAllowEmpty : std::false_type {};
template <class Options> struct HasAllowEmpty<Options, std::void_t<decltype(Options::allow_empty)>> : std::true_type {};

template <class T, class Options> Ref<T> make_field(lv_obj_t *parent, Options options)
{
    const bool required = options.required;
    std::optional<bool> allow;
    if constexpr (HasAllowEmpty<Options>::value) {
        allow = options.allow_empty;
    }
    const Ref<T> one = make_with<T>(parent, std::move(options));
    one->allow_and_require(allow, required);
    return one;
}

int turned_by(int value, int steps, int count);         // A number that goes around, by any number of steps

} // namespace arx
