#pragma once

#include "display.hpp"
#include "qr.hpp"

// More to show: codes, lines that arrive, names with their values, code, badges, and how far along a few steps are. qr.hpp makes the codes
// and needs no screen
namespace arx {

struct QrCodeOptions {
    std::string label{};                        // For who doesn't see it, and below it
    std::string text{};                         // What is in it: any bytes, up to 271 of them
    qr::Level level = qr::Level::Medium;        // How much of it may be unreadable
    int size = 0;                               // Across, with what has to stay empty around it. 0: 240 pixels on a 466 pixel screen
};

// Dark on light in every skin, as many readers need it so. It says that it is one and never what is in it, as that may be a password
class QrCode final : public Component {
public:
    QrCode(lv_obj_t *parent, QrCodeOptions options);
    bool set_text(const std::string &text);     // False if it is too long. Then it shows that, and no code
    bool fits() const { return _code.version > 0; }
    const qr::Code &code() const { return _code; }
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    int side() const;
    QrCodeOptions _options;
    qr::Code _code;
};
Ref<QrCode> qr_code(lv_obj_t *parent, QrCodeOptions options);

struct LogViewOptions {
    std::string label{};
    std::string id{};                           // "log" without a label
    std::vector<std::string> lines{};           // What is there already, the oldest first
    int rows = 6;                               // In view
    int most = 500;                             // Lines that it keeps. The oldest go
    int width = FILL;
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Lines that arrive. The newest is in view until somebody scrolls up. Then what is in view stays, and it says how many are new below. At
// the end it follows again. By dial a press holds it, and turning scrolls. To others it is a list, and the focused line is the last in view
class LogView : public Component {
public:
    static constexpr int MOST = 101;             // `most` in the catalogue's shown_as.json: a list with more isn't for it
    LogView(lv_obj_t *parent, LogViewOptions options);
    void add(std::string line);
    void clear();
    void to_end();
    bool follows() const { return _new < 0; }
    int unseen() const { return LV_MAX(0, _new); }      // Lines that arrived below since somebody scrolled up
    int count() const { return static_cast<int>(_options.lines.size()); }
    int stops() const override { return 1; }
    Box stop_box(int) const override;
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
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
    int last() const { return follows() ? count() - 1 : _last; }        // In view
    void show(int last);
    Box badge_box() const;
    std::string id_of(int line) const { return "line-" + std::to_string(_gone + line + 1); }
    LogViewOptions _options;
    int _gone = 0;                              // Lines that were dropped, so that those left keep their ids
    int _last = 0, _new = -1, _dragged = 0;     // -1: it follows
};
Ref<LogView> log_view(lv_obj_t *parent, LogViewOptions options);

struct KeyValue {
    std::string label{};
    std::string value{};
    std::string id{};                           // Made from the label if left out
};

struct KeyValuesOptions {
    std::string title{};
    std::vector<KeyValue> rows{};
    int width = FILL;
};

// Names, and across from each its value. One that is too long for that goes below its name, in as many lines as it needs
class KeyValues final : public Component {
public:
    KeyValues(lv_obj_t *parent, KeyValuesOptions options);
    void set_rows(std::vector<KeyValue> rows);
    bool set_value(const std::string &id, std::string value);       // Of the row with this id. False if there is none
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    KeyValuesOptions _options;
    std::vector<std::vector<std::string>> _below;       // The lines of a value, if it is below
};
Ref<KeyValues> key_values(lv_obj_t *parent, KeyValuesOptions options);

struct CodeBlockOptions {
    std::string label{};                        // Above it
    std::string id{};
    std::string text{};
    int rows = 0;                               // In view, and the dial scrolls. 0: all of them
    bool numbers = false;                       // Before each line
    int width = FILL;
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Text whose letters are all equally wide. A line that is too long goes on in the next row. With Fonts::mono in that font, and without
// one in that of small text, each letter in the middle of as much room as the widest needs
class CodeBlock final : public Component {
public:
    CodeBlock(lv_obj_t *parent, CodeBlockOptions options);
    void set_text(std::string text);
    int stops() const override { return _options.rows > 0 ? 1 : 0; }
    Box stop_box(int) const override { return {0, head(), bounds().w, bounds().h - head()}; }
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
    void turned(int steps) override;
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    int stop_radius(int) const override { return theme().card_radius(); }

private:
    struct Line {
        int number;                             // 0: it goes on from the row before
        std::string text;
    };
    const Face &face() const;
    int letter() const;                         // Width of one
    int head() const;
    void scroll_to(int row);
    int rows() const { return _options.rows > 0 ? _options.rows : static_cast<int>(_lines.size()); }
    CodeBlockOptions _options;
    std::vector<Line> _lines;
    int _from = 0, _dragged_from = 0;
};
Ref<CodeBlock> code_block(lv_obj_t *parent, CodeBlockOptions options);

struct BadgeRowOptions {
    std::string label{};                        // For who doesn't see it. Not drawn
    std::vector<BadgeOptions> badges{};
    int most = 0;                               // After so many it says how many more there are. 0: all are shown
    Align align = Align::Left;
    int width = FILL;
};

// Several badges beside each other, in as many rows as they need
class BadgeRow final : public Component {
public:
    BadgeRow(lv_obj_t *parent, BadgeRowOptions options);
    void set_badges(std::vector<BadgeOptions> badges);
    std::string reads() const override;         // All of them, also those that aren't shown

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    std::vector<BadgeOptions> shown() const;
    BadgeRowOptions _options;
    std::vector<Box> _places;
};
Ref<BadgeRow> badge_row(lv_obj_t *parent, BadgeRowOptions options);

struct StepProgressOptions {
    std::vector<std::string> steps{};           // Their names
    int step = 0;                               // The one that is being done, from 0. As many as there are: all are done
    float value = 0;                            // How far along that one is, 0 to 1
    Tone tone = Tone::Primary;
    int width = FILL;
};

// A bar in as many parts as there are steps, with the name of the one that is being done
class StepProgress final : public Component {
public:
    StepProgress(lv_obj_t *parent, StepProgressOptions options);
    void set(int step, float value = 0);
    int step() const { return _options.step; }
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    int count() const { return static_cast<int>(_options.steps.size()); }
    StepProgressOptions _options;
    Tween _at;                                  // In steps
};
Ref<StepProgress> step_progress(lv_obj_t *parent, StepProgressOptions options);

} // namespace arx
