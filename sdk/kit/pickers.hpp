#pragma once

#include "choose.hpp"

// Codes, times, colours and days
namespace kit {

struct KeypadOptions {
    std::string label{};
    std::string id{};
    int digits = 4;                             // Done after so many. 0: any number of them, and then a key to finish
    bool secret = true;                         // Dots instead of digits
    std::function<void(const std::string &)> on_done{};
};

// Digits, in a grid that fits a circle
class Keypad final : public Component {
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
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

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
    std::function<void(int hour, int minute)> on_change{};
};

// Two wheels. Press to set the hours, once more for the minutes.
class TimePicker final : public Component {
public:
    TimePicker(lv_obj_t *parent, TimeOptions options);
    int hour() const;
    int minute() const;
    void set(int hour, int minute);             // Doesn't call back
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    bool next_part() override;
    void stop_reached(int) override { _minutes = false; }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().card_radius(); }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    Box column(bool minutes) const;
    void put(bool minutes, float at);
    TimeOptions _options;
    bool _minutes = false;                      // Which one the dial sets
    int _hour, _minute;
    Tween _hours_at, _minutes_at;
    Fling _fling;
};
Ref<TimePicker> time_picker(lv_obj_t *parent, TimeOptions options);

struct ColorOptions {
    std::string label{};
    std::string id{};
    int hue = 0;                                // 0 to 359
    int light = 50;                             // 0 is black, 50 the pure colour, 100 white
    int size = 0;                               // Across. 0: as large as the screen allows
    std::function<void(uint32_t rgb)> on_change{};
};

// A ring of hues around the colour. Press to set the hue, once more for how light it is.
class ColorPicker final : public Component {
public:
    ColorPicker(lv_obj_t *parent, ColorOptions options);
    uint32_t color() const { return color_of(_options.hue, _options.light); }
    int hue() const { return _options.hue; }
    int light() const { return _options.light; }
    void set(int hue, int light);               // Doesn't call back
    static uint32_t color_of(int hue, int light);
    int stops() const override { return 1; }
    bool holds() const override { return true; }
    void turned(int steps) override;
    bool next_part() override;
    void stop_reached(int) override { _lights = false; }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_RADIUS_CIRCLE; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int ring() const;                           // Width of the ring
    bool reach_for(int x, int y, bool first);   // False if there is nothing to take hold of
    void put(bool light, int value);
    ColorOptions _options;
    bool _lights = false;
    int _grip = -1;                             // 0 the ring, 1 the arc in it, -1 neither
};
Ref<ColorPicker> color_picker(lv_obj_t *parent, ColorOptions options);

struct Date {
    int year = 2000, month = 1, day = 1;
    bool operator==(const Date &other) const { return year == other.year && month == other.month && day == other.day; }
};
int days_in(int year, int month);
int weekday_of(const Date &date);               // 0 is Sunday
Date days_after(Date date, int days);

struct CalendarOptions {
    std::string label{};
    std::string id{};
    Date date{};
    int first_weekday = 1;                      // 0 is Sunday, 1 Monday
    std::vector<std::string> months{};          // Twelve names. English if left out
    std::vector<std::string> weekdays{};        // Seven short names, from Sunday
    std::function<bool(const Date &)> marked{}; // A dot under days with something on them
    std::function<void(const Date &)> on_change{};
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

private:
    int column() const { return bounds().w / 7; }
    void month(int by);
    void put(const Date &date);
    CalendarOptions _options;
};
Ref<Calendar> calendar(lv_obj_t *parent, CalendarOptions options);

} // namespace kit
