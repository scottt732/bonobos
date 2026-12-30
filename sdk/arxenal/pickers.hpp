#pragma once

#include "choose.hpp"
#include "colour_math.hpp"
#include "dates.hpp"

// Codes, times, colours and days
namespace arx {

struct KeypadOptions {
    std::string label{};
    std::string id{};
    int digits = 4;                             // Done after so many. 0: any number of them, and then a key to finish
    bool secret = true;                         // Dots instead of digits
    std::function<void(const std::string &)> on_done{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Digits, in a grid that fits a circle
class Keypad : public Component {
public:
    Keypad(lv_obj_t *parent, KeypadOptions options);
    const std::string &entered() const { return _entered; }
    void clear();
    void on_done(std::function<void(const std::string &)> told) { _options.on_done = std::move(told); }
    void wrong();                               // Shakes, and starts over
    int stops() const override { return _options.digits ? 11 : 12; }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;     // Its keys, never what was entered

protected:
    ~Keypad() override;                                             // Overwrites that
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;
    virtual std::string says() const { return {}; }        // In place of its label, while nothing is entered

private:
    int place_of(int stop) const { return _options.digits && stop >= 9 ? stop + 1 : stop; }     // In the grid
    static std::string key_of(int place);
    KeypadOptions _options;
    std::string _entered;
    bool _wrong = false;
    Tween _shake;
};
Ref<Keypad> keypad(lv_obj_t *parent, KeypadOptions options);

struct TimeOptions {
    std::string label{};
    std::string id{};
    int hour = 0, minute = 0;
    int step = 1;                               // Minutes
    bool twelve = false;                        // 1 to 12, with AM and PM
    std::optional<int> second{};                // With this there is a third wheel, for the seconds. Left out: the time has none, and nobody is asked for them. So a time that has some is never shown without
    std::function<void(int hour, int minute)> on_change{};              // One of these two is another
    std::function<void(int hour, int minute, int second)> on_time{};    // One of these three is, after on_change: the time as a whole. Only where there are seconds
    std::vector<DisabledPart> disabled_parts{};     // "hour", "minute", "second"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Two wheels, or three with the seconds. Press to set the hours, and once more for each of the others
class TimePicker final : public Component {
public:
    TimePicker(lv_obj_t *parent, TimeOptions options);
    int hour() const;
    int minute() const;
    std::optional<int> second() const { return _options.second; }
    void set(int hour, int minute);             // Doesn't call back, nor does the next
    void set_second(std::optional<int> second); // Nothing takes the wheel away
    int stops() const override { return 1; }
    bool holds() const override { return can_use(0); }
    std::optional<PartMark> part_mark(const std::string &part) const override;
    bool can_use(int) const override { return first_from(0) < parts(); }
    void turned(int steps) override;
    bool next_part() override;
    void taken() override { _part = LV_MIN(first_from(0), parts() - 1); }
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-hour -minute -second"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    Result perform(const std::string &id, const Operation &operation) override;
    void parts_changed() override;
    bool part_is_off(int part) const override { return !can(part); }

private:
    enum : int { Hour, Minute, Second };        // Its parts, by their place
    static const char *name_of(int part);       // What others and an app call it
    int parts() const { return _options.second ? 3 : 2; }
    int rows(int part) const { return part == Hour ? 24 : part == Minute ? 60 / _options.step : 60; }
    bool can(int part) const { return !off(name_of(part)); }
    int first_from(int part) const;             // The first that can be changed, from this one on. As many as there are if none can
    int part_at(int x) const;
    int each() const;                           // How wide a wheel is
    Box column(int part) const;
    Tween &at(int part) { return part == Hour ? _hours_at : part == Minute ? _minutes_at : _seconds_at; }
    int row(int part) const { return part == Hour ? _hour : part == Minute ? _minute : _options.second.value_or(0); }
    void put(int part, float at);
    void step(int part, int steps);
    TimeOptions _options;
    int _part = Hour;                           // Which one the dial sets
    int _hour, _minute;                         // Where the wheels are
    bool _told = false;                         // The app heard of a change, whatever it made of that

    int _exact = 0;                             // The minute that it is. A person can only set steps, the app any
    Tween _hours_at, _minutes_at, _seconds_at;
    Dragged _drag;
};
Ref<TimePicker> time_picker(lv_obj_t *parent, TimeOptions options);

enum class ColorLayout : uint8_t {
    Ring,           // The hue around, the others on arcs in it
    Square,         // Saturation and value on a square, with a bar for the hue beside it
    Sliders,        // A track for each
};

// What a person set. It is also just the colour, 0xRRGGBB, for who doesn't want more
struct PickedColor {
    uint32_t rgb;
    int hue, saturation, light, alpha;          // Of HSL, in every layout. Degrees, and the others in percent
    operator uint32_t() const { return rgb; }
};

struct ColorOptions {
    std::string label{};
    std::string id{};
    int hue = 0;                                // 0 to 359
    int light = 50;                             // 0 is black, 50 the pure colour, 100 white
    int size = 0;                               // Across. 0: as large as the screen allows
    std::function<void(const PickedColor &color)> on_change{};
    // Left out, it is for a lamp: a ring that sets a hue and how light it is
    int saturation = -1;                        // 0 to 100, of HSL. -1: 100, and a ring doesn't ask for it
    int alpha = -1;                             // Percent. -1: opaque, and it doesn't ask for it
    ColorLayout layout = ColorLayout::Ring;
    bool empty_middle = false;                  // Nothing is written in the middle of the ring, for who writes it elsewhere. Only the colour is there
    std::function<void(uint32_t rgba)> on_rgba{};       // As on_change, with the alpha channel
    std::vector<DisabledPart> disabled_parts{};         // "hue", "saturation", "light" (or "value" in a square), "alpha"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A colour by its hue, how light it is, and if wanted its saturation and alpha. Press to set the hue, once more for each of the
// others, and then once more to let go.
class ColorPicker final : public Component {
public:
    ColorPicker(lv_obj_t *parent, ColorOptions options);
    uint32_t color() const;
    uint32_t rgba() const { return colour::with_alpha(color(), _alpha); }
    int hue() const;
    int saturation() const;                     // Of HSL, as `light`, in every layout
    int light() const;
    int alpha() const { return colour::percent_of(_alpha); }
    void set(int hue, int light);               // Doesn't call back, nor does the next
    void set_rgba(uint32_t rgba);               // One that is only for a hue and how light it is takes these from it
    static uint32_t color_of(int hue, int light);
    int stops() const override { return 1; }
    Box stop_box(int stop) const override;
    bool holds() const override { return can_use(0); }
    std::optional<PartMark> part_mark(const std::string &part) const override;
    bool can_use(int) const override { return first_from(0) < parts(); }
    void turned(int steps) override;
    bool next_part() override;
    bool lets_go_by_itself() const override { return is_lamp(); }       // As it always did. The new ones don't
    void taken() override { _part = LV_MIN(first_from(0), parts() - 1); }
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-hue -saturation -light -value -alpha"; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;
    void parts_changed() override;
    bool part_is_off(int part) const override { return !can(static_cast<What>(part)); }

private:
    enum class What : uint8_t { Hue, Saturation, Third, Alpha };        // The third is how light it is, or the value of HSV
    bool is_lamp() const { return _options.layout == ColorLayout::Ring && _options.saturation < 0 && _options.alpha < 0; }
    bool is_square() const { return _options.layout == ColorLayout::Square; }
    int parts() const;
    What part_at(int index) const;
    int index_of(What what) const;
    std::string name_of(What what) const;       // What others and an app call it: "light"
    bool can(What what) const { return !off(name_of(what)); }
    int first_from(int index) const;            // Of its parts the first one that can be changed. As many as there are if none can
    int part_in(int grip) const;
    bool write_whole(Painter &p, const std::string &words, Box box, uint32_t ink) const;       // As large as it fits, in two lines at most. False, and nothing is written, if it doesn't
    struct Fine {
        float hue, saturation, third;
        int alpha;
    };
    void be(const Fine &now, const std::function<void()> &again);
    bool says_nothing_of_others(uint32_t rgba, const Fine &read) const;
    int value_of(What what) const;
    const char *word_of(What what) const;       // Its id
    std::string letter_of(What what) const { return letter_for(name_of(what), word(std::string(word_of(what)) + "_letter")); }
    std::string written_of(What what) const { return written_name(name_of(what), word(word_of(what))); }
    uint32_t color_with(What what, float value) const;
    void put_hsl(float hue, float saturation, float light);
    void tell();                                // Calls back
    void put(What what, float value) { put(what, value, What::Hue, -1); }
    void put(What what, float value, What other, float other_value);    // From a person. Two at once on the square
    int ring() const;                           // Width of the ring
    float hues() const;                         // How far from its middle the middle of the ring is. The handle is wider than the ring, and has all of its room in here
    float less() const;                         // A small one has less between its parts: from 0 to 1
    float arc_start(int arc) const;
    float arc_sweep() const;
    int square_top() const;
    Box area(What what) const;                  // In the square layout and that of sliders
    void paint_ring(Painter &p);
    void paint_areas(Painter &p);
    void paint_words(Painter &p, Box box);
    bool reach_for(int x, int y, bool first);   // False if there is nothing to take hold of
    bool reach_area(int x, int y, bool first);
    ColorOptions _options;
    struct {
        float saturation = -1, third = -1, was = 0;
    } _kept;                                // What the app said for a square, as long as it is there: black has none
    float _hue = 0, _saturation = 100, _third = 50;     // Degrees and percent, as fine as the colour that was set
    int _alpha = 255;
    int _part = 0;                              // What the dial sets
    int _grip = -1;                             // Which part a finger has, -1 none, -2 not decided yet
};
Ref<ColorPicker> color_picker(lv_obj_t *parent, ColorOptions options);

struct CalendarOptions {
    std::string label{};
    std::string id{};
    Date date{};
    int first_weekday = 1;                      // 0 is Sunday, 1 Monday
    std::vector<std::string> months{};          // Twelve names. English if left out
    std::vector<std::string> weekdays{};        // Seven short names, from Sunday
    std::function<bool(const Date &)> marked{}; // A dot under days with something on them
    std::function<void(const Date &)> on_change{};
    std::function<void(const Date &)> on_done{};    // A person changed it and went elsewhere, or somebody chose a day by its id
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One month. Press, and the dial goes from day to day, also into the next month.
class Calendar final : public Component {
public:
    Calendar(lv_obj_t *parent, CalendarOptions options);
    const Date &date() const { return _options.date; }
    void set(const Date &date);                 // Doesn't call back
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    Result perform(const std::string &id, const Operation &operation) override;
    void changed() override { Component::changed(); _begun.is(dates::text(_options.date), _by_hand); }
    void come_to() override { _begun.at(dates::text(_options.date)); }
    void gone_from() override;

private:
    int column() const { return bounds().w / 7; }
    void month(int by);
    std::string month_name(int month) const;    // From 1
    std::string weekday_name(int day) const;    // From 0, Sunday
    void put(const Date &date);
    void say_done();
    CalendarOptions _options;
    Begun _begun;
    bool _by_hand = false;
};
Ref<Calendar> calendar(lv_obj_t *parent, CalendarOptions options);

} // namespace arx
