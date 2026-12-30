#pragma once

#include "controls.hpp"

// Things that hold and explain other things
namespace arx {

struct BadgeOptions {
    std::string text{};             // Left out: a dot
    Tone tone = Tone::Primary;
    Variant variant = Variant::Solid;
};

class Badge final : public Component {
public:
    Badge(lv_obj_t *parent, BadgeOptions options);
    void set_text(std::string text);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    BadgeOptions _options;
};
Ref<Badge> badge(lv_obj_t *parent, BadgeOptions options);
Extent badge_size(const Theme &theme, const std::string &text);
void paint_badge(Painter &p, Box box, const BadgeOptions &options, uint32_t behind);       // For rows of them

struct AvatarOptions {
    std::string name{};                     // Its initials are drawn if there is no picture and no icon
    const Icon *icon = nullptr;
    const lv_image_dsc_t *picture = nullptr;    // Has to stay where it is
    Size size = Size::Medium;
    Tone tone = Tone::Primary;
    bool dot = false;                       // Such as for someone who is home
};

class Avatar final : public Component {
public:
    Avatar(lv_obj_t *parent, AvatarOptions options);
    void set_picture(const lv_image_dsc_t *picture);
    void set_dot(bool dot);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return theme().px(8); }

private:
    AvatarOptions _options;
};
Ref<Avatar> avatar(lv_obj_t *parent, AvatarOptions options);
std::string initials(const std::string &name);
void paint_avatar(Painter &p, Box box, const AvatarOptions &options, uint32_t behind);      // For rows

struct CardOptions {
    std::string title{};
    std::string text{};
    const Icon *icon = nullptr;
    std::string id{};
    int gap = -1;
    bool flush = false;                     // Rows in it go up to its edges
    std::function<void()> on_press{};       // The whole card is a button
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A surface with a title, and whatever is put into content()
class Card final : public Component {
public:
    Card(lv_obj_t *parent, CardOptions options);
    lv_obj_t *content();                    // Made when it is asked for
    void set_text(std::string text);
    int stops() const override { return _options.on_press ? 1 : 0; }
    void activate(int) override { call(_options.on_press); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    Result perform(const std::string &id, const Operation &operation) override;
    void restyled() override;

private:
    int head(int width);                    // Lays out the words, and returns their height
    CardOptions _options;
    Inside _content;
    std::vector<std::string> _lines;
};
Ref<Card> card(lv_obj_t *parent, CardOptions options = {});

enum class Trailing : uint8_t { None, Chevron, Switch, Check };

struct RowOptions {
    std::string label{};
    std::string detail{};                   // Below the label
    std::string value{};                    // At the end
    std::string id{};
    const Icon *icon = nullptr;
    std::string avatar{};                   // A name, drawn as its initials
    Tone tone = Tone::Neutral;              // Of the icon, and of a label that warns
    Trailing trailing = Trailing::None;
    bool on = false;                        // For Switch and Check
    std::function<void()> on_press{};
    std::function<void(bool)> on_change{};  // For Switch and Check
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One line of a list: something before, a label with a detail, something after. Rows that follow each other are
// divided by a line.
class Row final : public Component {
public:
    Row(lv_obj_t *parent, RowOptions options);
    void set_value(std::string value);
    void set_detail(std::string detail);
    bool on() const { return _options.on; }
    void set_on(bool on);
    int stops() const override { return switches() || _options.on_press ? 1 : 0; }
    void activate(int) override;
    void describe(std::vector<Affordance> &to) const override;
    Part part() const override { return Part::Row; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    bool switches() const { return _options.trailing == Trailing::Switch || _options.trailing == Trailing::Check; }
    int words_height() const;
    RowOptions _options;
    std::vector<std::string> _name, _value, _lines;     // The second only where it has no room beside the name
    Tween _sway;
};
Ref<Row> row(lv_obj_t *parent, RowOptions options);

// A small heading over a group
class Section final : public Component {
public:
    Section(lv_obj_t *parent, std::string label, std::string value);
    void set_value(std::string value);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    std::string _value;
};
Ref<Section> section(lv_obj_t *parent, std::string label, std::string value = {});

class Divider final : public Component {
public:
    Divider(lv_obj_t *parent, std::string label);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }
};
Ref<Divider> divider(lv_obj_t *parent, std::string label = {});

// Words, broken into lines
struct TextOptions {
    std::string text{};
    bool muted = false;
    bool title = false;
    Align align = Align::Center;
    int max_lines = 0;                      // 0: all of them
    int width = FILL;
};

class Text final : public Component {
public:
    Text(lv_obj_t *parent, TextOptions options);
    void set_text(std::string text);
    void set_max_lines(int lines);
    int lines() const { return static_cast<int>(_lines.size()); }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    const Face &face() const { return _options.title ? theme().fonts.title : theme().fonts.text; }
    TextOptions _options;
    std::vector<std::string> _lines;
};
Ref<Text> text(lv_obj_t *parent, TextOptions options);

struct AlertOptions {
    std::string title{};
    std::string text{};
    std::string id{};
    Tone tone = Tone::Primary;
    const Icon *icon = nullptr;             // Left out: one that fits the tone
    bool can_close = false;
    std::function<void()> on_close{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Something to know, in between other things
class Alert final : public Component {
public:
    Alert(lv_obj_t *parent, AlertOptions options);
    void set(std::string title, std::string text);      // One that a person closed shows again, if it says something else now
    int stops() const override { return _options.can_close ? 1 : 0; }
    Box stop_box(int) const override;
    void activate(int) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    AlertOptions _options;
    bool _closed = false;                   // By a person
    std::vector<std::string> _lines;
};
Ref<Alert> alert(lv_obj_t *parent, AlertOptions options);
const Icon &icon_of(Tone tone);

struct EmptyOptions {
    const Icon *icon = nullptr;
    std::string title{};
    std::string text{};
    std::string action{};                   // A button below, such as "Add one"
    std::function<void()> on_action{};
};

// What to show where there is nothing yet, and what to do about it
class Empty final : public Component {
public:
    Empty(lv_obj_t *parent, EmptyOptions options);
    int stops() const override { return _options.action.empty() ? 0 : 1; }
    Box stop_box(int stop) const override;
    void activate(int) override { call(_options.on_action); }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    EmptyOptions _options;
    std::vector<std::string> _lines;
};
Ref<Empty> empty(lv_obj_t *parent, EmptyOptions options);

struct Moment {
    std::string title{};
    std::string detail{};
    std::string time{};
    Tone tone = Tone::Primary;
    bool done = true;                       // Otherwise it is still to come
};

class Timeline final : public Component {
public:
    Timeline(lv_obj_t *parent, std::vector<Moment> moments);
    void set(std::vector<Moment> moments);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    std::vector<Moment> _moments;
};
Ref<Timeline> timeline(lv_obj_t *parent, std::vector<Moment> moments);

// Where someone is in a few steps
class Steps final : public Component {
public:
    Steps(lv_obj_t *parent, std::vector<std::string> steps, int now);
    void set(int now);                      // The number of steps when all are done
    int now() const { return _now; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    std::vector<std::string> _steps;
    int _now;
};
Ref<Steps> steps(lv_obj_t *parent, std::vector<std::string> steps, int now = 0);

// The way to where one is. The last part is here, the others lead back. What doesn't fit is left out from the start.
class Breadcrumb final : public Choosing {
public:
    static constexpr int MOST = 8;             // `most` in the catalogue's shown_as.json: a list with more isn't for it
    Breadcrumb(lv_obj_t *parent, std::string label, std::vector<Choice> path, std::function<void(int)> on_change);
    int stops() const override { return LV_MAX(0, Choosing::stops() - 1); }
    Box stop_box(int stop) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool sets_one() const override { return false; }

private:
    std::vector<Box> _parts;
};
Ref<Breadcrumb> breadcrumb(lv_obj_t *parent, std::string label, std::vector<Choice> path, std::function<void(int)> on_change = {});

struct TableOptions {
    std::vector<std::string> head{};
    std::vector<std::vector<std::string>> rows{};
    std::vector<Align> align{};             // By column. Left if left out
    int width = FILL;
};

class Table final : public Component {
public:
    Table(lv_obj_t *parent, TableOptions options);
    void set_rows(std::vector<std::vector<std::string>> rows);

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    TableOptions _options;
    std::vector<int> _columns;
};
Ref<Table> table(lv_obj_t *parent, TableOptions options);

} // namespace arx
