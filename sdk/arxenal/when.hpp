#pragma once

#include <array>
#include "dates.hpp"
#include "field.hpp"
#include "values.hpp"

// Dates and lengths of time: fields to set them, and what counts them down or up. dates.hpp has what needs no screen. None of it
// knows what time it is: an app says so
namespace arx {

// What a date and a range of dates share: days, months and years as parts, in one order
class DaysField : public Field {
public:
    using Field::why_not;
    Reason why_not() const override;
    Reason why_not(const std::string &text) const override;
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override;
    void clear() { hold_value({}); }            // If it may be empty
    int stops() const override { return 3 * _count; }

protected:
    struct About {                              // What the options of both have
        DateOrder order;
        std::string first, last, today;
        bool allow_empty;
    };
    DaysField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, int count, About about);
    std::string text() const;                   // 2026-12-28, and with two of them a / between
    Date day(int which) const { return _days[static_cast<size_t>(which)].is; }
    bool is_empty() const { return _empty; }
    virtual void tell() = 0;                    // Calls back

    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    void empty_part(int part) override;         // A day and a month start again at 1. A year stays, as none is the least
    int goes_to(char letter, int part) const override { return letter == '.' || letter == '-' || letter == '/' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return text(); }
    bool has_note() const override { return true; }
    bool number_of(int part, Affordance &to) const override;
    std::string part_name(int part, const std::string &ending) const override;

private:
    char what(int part) const { return dates::parts_of(_about.order)[part % 3]; }
    bool parse(const std::string &text, std::array<Date, 2> &to) const;
    const char *problem(const std::array<Date, 2> &days) const;
    void put(const std::array<Date, 2> &days, bool empty);
    void begin_with_today();                    // One that is empty begins with today
    About _about;
    int _count;
    std::array<dates::Setting, 2> _days;
    bool _empty = false;
};

struct DateFieldOptions {
    std::string label{};
    std::string id{};
    std::string value{};                        // 2026-12-28. Left out: 1 January 2000, or nothing if it may be empty
    DateOrder order = DateOrder::DayMonthYear;
    std::string first{}, last{};                // The first and the last that will do
    std::string today{};                        // What an empty one begins with once somebody turns it
    bool allow_empty = false;
    bool week = false;                          // Says the number of the week, too
    int first_weekday = 1;                      // For that number. 0 is Sunday, 1 Monday
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A day in three parts
class DateField final : public DaysField {
public:
    DateField(lv_obj_t *parent, DateFieldOptions options);
    std::string value() const { return text(); }
    const char *id_endings() const override { return "-day -month -year"; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    void tell() override { call(_options.on_change, value(), is_valid()); }
    std::string note() const override;          // Which day of the week it is

private:
    DateFieldOptions _options;
};
Ref<DateField> date_field(lv_obj_t *parent, DateFieldOptions options);

struct DateRangeOptions {
    std::string label{};
    std::string id{};
    std::string value{};                        // 2026-12-24/2026-12-31
    DateOrder order = DateOrder::DayMonthYear;
    std::string first{}, last{};                // For both
    std::string today{};
    bool allow_empty = false;
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// From one day until another, both of them in it. Neither moves the other: if it ends before it begins, it says so
class DateRange final : public DaysField {
public:
    DateRange(lv_obj_t *parent, DateRangeOptions options);
    std::string value() const { return text(); }
    int days() const;                           // Both count. 0 if there are none
    const char *id_endings() const override { return "-from-day -from-month -from-year -until-day -until-month -until-year"; }

protected:
    void tell() override { call(_options.on_change, value(), is_valid()); }
    std::string note() const override;          // How many days
    bool breaks() const override { return true; }
    bool keeps_rows() const override { return true; }
    int row_of(int part, int rows) const override { return part * rows / 6; }

private:
    DateRangeOptions _options;
};
Ref<DateRange> date_range(lv_obj_t *parent, DateRangeOptions options);

struct DurationFieldOptions {
    std::string label{};
    std::string id{};
    int value = 0;                              // Seconds
    bool days = false;                          // Has a part for days, and hours up to 23. Without it hours go up to 99
    bool seconds = true;                        // Has a part for seconds
    int min = 0, max = 0;                       // Seconds that will do. 0 for `max`: no limit
    int width = FILL;
    std::function<void(int seconds, bool valid)> on_change{};
    std::function<void(int seconds)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// How long: hours, minutes and seconds, each a part
class DurationField final : public Field {
public:
    DurationField(lv_obj_t *parent, DurationFieldOptions options);
    int value() const { return _seconds; }
    bool set_value(int seconds);                // Doesn't call back. False, and nothing changed, if it won't do or can't be shown
    using Field::why_not;
    Reason why_not() const override { return problem(_seconds); }
    Reason why_not(const std::string &text) const override;
    void hold_value(const std::string &text) override;
    int stops() const override { return 2 + (_options.days ? 1 : 0) + (_options.seconds ? 1 : 0); }
    const char *id_endings() const override { return "-days -hours -minutes -seconds"; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return std::to_string(_seconds); }
    void tell_done() override { call(_options.on_done, _seconds); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == '.' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return lengths::text(_seconds, _options.days, _options.seconds); }
    std::string note() const override;          // What the dial is on
    bool has_note() const override { return true; }
    bool number_of(int part, Affordance &to) const override;
    std::string part_name(int part, const std::string &ending) const override;

private:
    int which(int part) const { return part + (_options.days ? 0 : 1); }        // 0 is days
    int most(int part) const;
    int of(int part) const;
    void put(int part, int to);
    Reason problem(int seconds) const;
    DurationFieldOptions _options;
    int _seconds = 0;
};
Ref<DurationField> duration_field(lv_obj_t *parent, DurationFieldOptions options);

// Milliseconds since anything, as long as it only goes on. The app's: a test hands in its own
using Clock = std::function<int64_t()>;

// What counts time. It asks the clock that it was given, and stands still without one
class Counting : public Component {
public:
    void start();
    void stop();                                // It goes on from there with start()
    void reset();                               // To nothing gone, running or not
    bool running() const { return _running; }
    int64_t elapsed() const;                    // Milliseconds, without the time it was stopped
    void tick();                                // Looks at the clock now. It does so by itself ten times in a second

protected:
    Counting(lv_obj_t *parent, std::string label, Clock clock, int64_t elapsed, bool running);
    ~Counting() override;
    int reach() const override { return 0; }
    virtual std::string time() const = 0;       // As it is drawn
    virtual void ticked() {}
    int64_t clock() const { return _clock ? _clock() : 0; }

private:
    Clock _clock;
    int64_t _gone, _since;                      // Before it was started last, and when that was
    bool _running;
    std::string _drawn;
    lv_timer_t *_timer;
};

struct CountdownOptions {
    std::string label{};                        // Below the time
    int64_t length = 60000;                     // Milliseconds
    int64_t elapsed = 0;                        // How much of it has gone already
    bool running = true;
    Clock clock{};
    Tone tone = Tone::Primary;
    int size = 0;                               // Across. 0: 200 pixels on a 466 pixel screen
    std::function<void()> on_done{};            // Once, when nothing is left
};

// A ring that runs down, with the time that is left
class Countdown final : public Counting {
public:
    Countdown(lv_obj_t *parent, CountdownOptions options);
    int64_t remaining() const;             // Milliseconds
    void set_length(int64_t ms);                // It is done again when that has gone
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    std::string time() const override { return lengths::shown(remaining(), false, true); }
    void ticked() override;

private:
    CountdownOptions _options;
    bool _done;
};
Ref<Countdown> countdown(lv_obj_t *parent, CountdownOptions options);

struct StopwatchOptions {
    std::string label{};                        // Above the time
    int64_t elapsed = 0;                        // Milliseconds
    bool running = true;
    Clock clock{};
    bool tenths = false;
    int width = NATURAL;
};

// The time that has gone, in large digits
class Stopwatch final : public Counting {
public:
    Stopwatch(lv_obj_t *parent, StopwatchOptions options);
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    std::string time() const override { return lengths::shown(elapsed(), _options.tenths, false); }

private:
    StopwatchOptions _options;
};
Ref<Stopwatch> stopwatch(lv_obj_t *parent, StopwatchOptions options);

// "1 hour, 3 minutes, 20 seconds", for who hears it
std::string spoken_length(int seconds);

} // namespace arx
