#pragma once

#include "display.hpp"

// For what can't be undone: nothing here is done by one press, neither a person's nor that of another program
namespace arx {

// What the three share. To others each is an action that only `confirm` does, with the key of what was seen: Op::Confirm. An
// `invoke` is refused. A person who stops halfway has done nothing, and it says so where its label is, until something else happens
class Confirming : public Component {
public:
    Reason refused() const override { return _refused; }
    // Who has only a click can neither hold nor slide. It never does it, and brings a second button that says what it will do and has the focus: a click on that is the yes. Going
    // elsewhere, beginning to hold or slide, back, or something that covers it takes the question away, and no time does. A press that was too short never asks
    bool asks() const { return _asks; }
    void clicked(int stop) override;
    void covered() override { take_back(); }
    void left() override { forgive(), take_back(); }
    void stop_reached(int stop) override { forgive(), stop ? void() : take_back(); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Confirming(lv_obj_t *parent, std::string id, std::string label, Confirm how, Tone tone, std::function<void()> on_confirm);
    Result perform(const std::string &id, const Operation &operation) override;
    void enabled_changed() override { forgive(), take_back(); }
    void lost() override { take_back(); }
    void take_back();
    Extent with_question(Extent own) const;     // And below it the button that asks, while it is there
    int own_height() const;                     // Without that
    Box question_box() const;
    void paint_question(Painter &p) const;
    void confirm();                             // It was: calls back
    void refuse(const char *why);
    void forgive();
    std::string words() const { return _refused ? _refused.words : label(); }
    void paint_words(Painter &p, Box box, uint32_t ink);        // The label, or what it says in its place

    Tone _tone;

private:
    Confirm _how;
    Reason _refused{};
    bool _asks = false;
    std::function<void()> _on_confirm;
};

struct HoldToConfirmOptions {
    std::string label{};
    std::string id{};
    const Icon *icon = nullptr;                 // In the ring
    Tone tone = Tone::Danger;
    int ms = 1500;                              // How long it has to be held
    int width = FILL;
    std::function<void()> on_confirm{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A button that has to be held until its ring is full. How long that is goes by when it went down and when it came up, as who saw it says: Stage::press_down(at) and press_up(at), and the times of LVGL's
// input events. Never by when the loop got to them: of a while in which nothing ran nobody knows what happened, so it hardly counts. By dial it is held down, too: Stage::press_down() and press_up(). A finger
// that goes elsewhere, a turn, or being disabled meanwhile end it, and it starts from nothing the next time
class HoldToConfirm final : public Confirming {
public:
    HoldToConfirm(lv_obj_t *parent, HoldToConfirmOptions options);
    float share() const { return _share; }      // Of its time, from 0 to 1
    int stops() const override { return asks() ? 2 : 1; }
    Box stop_box(int stop) const override { return stop ? question_box() : Box{0, 0, bounds().w, own_height()}; }
    bool held_down() const override { return stage()->focused() != this || stage()->focused_stop() == 0; }
    void pushed(bool down) override;
    void activate(int stop) override;           // A press that is over at once

protected:
    ~HoldToConfirm() override;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    void enabled_changed() override;

private:
    void step();
    void show_share();                          // And confirms if that is all
    void stop();
    HoldToConfirmOptions _options;
    void count(const Stage::Moment &now);
    lv_timer_t *_timer = nullptr;               // While it is held
    uint32_t _since = 0, _seen = 0, _held = 0;  // When it began, when it was looked at last, and how long it was held as far as anybody knows
    float _share = 0;
};
Ref<HoldToConfirm> hold_to_confirm(lv_obj_t *parent, HoldToConfirmOptions options);

struct SlideToConfirmOptions {
    std::string label{};
    std::string id{};
    const Icon *icon = nullptr;                 // On the handle. Left out: an arrow
    Tone tone = Tone::Danger;
    int width = FILL;
    std::function<void()> on_confirm{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A handle that has to go all the way across. Its end confirms, by finger and by dial alike, so that a dial that only turns can do it, too. By dial a press
// takes it, and ten steps bring it there. Let go of before that, nothing was done. After that it is at its start again, and what still comes of the same
// drag, or of the same turning where there is nothing else for the dial, does nothing
class SlideToConfirm final : public Confirming {
public:
    static constexpr int STEPS = 10;
    SlideToConfirm(lv_obj_t *parent, SlideToConfirmOptions options);
    float at() const { return static_cast<float>(_step) / STEPS; }
    int stops() const override { return asks() ? 2 : 1; }
    Box stop_box(int stop) const override { return stop ? question_box() : Box{0, 0, bounds().w, own_height()}; }
    bool holds() const override { return stage()->focused() != this || stage()->focused_stop() == 0; }
    void activate(int stop) override;           // Only its question is pressed
    bool lets_go_by_itself() const override { return false; }
    void taken() override;
    void turned(int steps) override;
    bool next_part() override;
    void let_go() override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;

private:
    int way() const;                            // Pixels that the handle can go
    void put(float at);
    void arrive();                              // At its end
    void give_up();                             // Somewhere before that
    SlideToConfirmOptions _options;
    int _step = 0;                              // Of ten. A finger is between them: _at
    bool _dragged = false;
    bool _done = false;                         // By the drag or the turning that is still going on
    Tween _at;
};
Ref<SlideToConfirm> slide_to_confirm(lv_obj_t *parent, SlideToConfirmOptions options);

struct ReadFirstOptions {
    std::string title{};
    std::string text{};
    std::string id{};                           // Made from the title, or else from the button
    std::string button{};                       // What it says, such as "I agree"
    Tone tone = Tone::Primary;                  // Of the button
    int height = 0;                             // Of the text. 0: a third of the screen
    int width = FILL;
    std::function<void()> on_confirm{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A text, and a button that does nothing before the text was scrolled to its end. By dial a press holds the text, and turning goes
// through its lines. One that fits is read as soon as it is there. Others get the whole text, and with another text what they were shown doesn't count
class ReadFirst final : public Confirming {
public:
    void clicked(int stop) override { Component::clicked(stop); }
    ReadFirst(lv_obj_t *parent, ReadFirstOptions options);
    void set_text(std::string title, std::string text);     // Has to be read again, if it is another one
    bool is_read() const { return _read; }
    int stops() const override { return 2; }
    Box stop_box(int stop) const override;
    bool holds() const override { return stage()->focused() != this || stage()->focused_stop() != 1; }
    bool lets_go_by_itself() const override { return false; }
    void turned(int steps) override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    void restyled() override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;

private:
    int rows() const { return _rows; }
    void scroll_to(int line);
    ReadFirstOptions _options;
    std::vector<std::string> _lines;
    int _rows = 1, _from = 0, _high = 0, _dragged_from = 0;     // Lines in view, the first of them, and the height of the text's box
    bool _read = false, _there = false;
};
Ref<ReadFirst> read_first(lv_obj_t *parent, ReadFirstOptions options);

} // namespace arx
