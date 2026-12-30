#pragma once

#include <array>
#include "clocks.hpp"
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
    Reason why_not(const std::string &text) const override;
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override;
    int parts() const override { return 3 * _count; }

protected:
    struct About {                              // What the options of both have
        DateOrder order;
        std::string first, last, today;
    };
    DaysField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, int count, About about);
    std::string text() const;                   // 2026-12-28, and with two of them a / between
    Date day(int which) const { return _days[static_cast<size_t>(which)].is; }
    void start_with(const std::optional<std::string> &value);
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
    Reason why_it_wont() const override;
    void begin_again() override;
    void put(const std::array<Date, 2> &days);
    void begin_with_today();                    // One that is empty begins with today
    About _about;
    int _count;
    std::array<dates::Setting, 2> _days;
};

struct DateFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // 2026-12-28. Empty: none if that is allowed, or else 1 January 2000. Nothing: nobody knows it
    DateOrder order = DateOrder::DayMonthYear;
    std::string first{}, last{};                // The first and the last that will do
    std::string today{};                        // What an empty one begins with once somebody turns it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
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
    std::optional<std::string> value = "";      // 2026-12-24/2026-12-31. Empty and nothing as for date_field
    DateOrder order = DateOrder::DayMonthYear;
    std::string first{}, last{};                // For both
    std::string today{};
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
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
    FieldNumber value = 0;                      // Seconds. It can be none, or nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    bool days = false;                          // Has a part for days, and hours up to 23. Without it hours go up to 99
    bool seconds = true;                        // Has a part for seconds
    int min = 0, max = 0;                       // Seconds that will do. 0 for `max`: no limit
    int width = FILL;
    std::function<void(FieldNumber seconds, bool valid)> on_change{};
    std::function<void(FieldNumber seconds)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// How long: hours, minutes and seconds, each a part
class DurationField final : public Field {
public:
    DurationField(lv_obj_t *parent, DurationFieldOptions options);
    FieldNumber value() const { return !known() ? FieldNumber() : is_empty() ? FieldNumber::none() : FieldNumber(_seconds); }
    bool set_value(FieldNumber seconds);        // Doesn't call back. False, and nothing changed, if it won't do or can't be shown
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    void hold_value(const std::string &text) override;
    int parts() const override { return 2 + (_options.days ? 1 : 0) + (_options.seconds ? 1 : 0); }
    const char *id_endings() const override { return "-days -hours -minutes -seconds"; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value().text(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == '.' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return has_value() ? lengths::text(_seconds, _options.days, _options.seconds) : std::string(); }
    std::string note() const override;          // What the dial is on
    bool has_note() const override { return true; }
    bool number_of(int part, Affordance &to) const override;
    std::string part_name(int part, const std::string &ending) const override;

private:
    Reason why_it_wont() const override { return problem(_seconds); }
    void begin_again() override { _seconds = 0; }
    int which(int part) const { return part + (_options.days ? 0 : 1); }        // 0 is days
    int most(int part) const;
    int of(int part) const;
    void put(int part, int to);
    Reason problem(int seconds) const;
    DurationFieldOptions _options;
    int _seconds = 0;
};
Ref<DurationField> duration_field(lv_obj_t *parent, DurationFieldOptions options);

struct TimeFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // 06:45, or 06:45:30. Empty: none if that is allowed, or else `first`, or midnight. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    int step = 60;                              // Seconds. 60: whole minutes, and no part for seconds. 1: with one. A value that has seconds keeps them, and its part, whatever this says
    std::string first{}, last{};                // The first and the last time that will do, both of the same day. With the first after the last none will: a night is two fields
    bool twelve = false;                        // 1 to 12, with AM or PM as a part of its own. What it gives back is 18:45 all the same
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A time of a day, in parts. Seconds never come or go by themselves: 06:45 and 06:45:00 are two values
class TimeField final : public Field {
public:
    TimeField(lv_obj_t *parent, TimeFieldOptions options);
    std::string value() const;
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it won't do
    void hold_value(const std::string &text) override;       // Also one that is too early or too late
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    bool has_seconds() const { return _time.second >= 0; }
    int parts() const override { return 2 + (has_seconds() ? 1 : 0) + (_options.twelve ? 1 : 0); }
    const char *id_endings() const override { return "-hour -minute -second"; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    void enter_letter(const std::string &letter) override;
    void empty_part(int part) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == '.' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;          // What the dial is on
    bool has_note() const override { return true; }
    bool number_of(int part, Affordance &to) const override;
    std::string part_name(int part, const std::string &ending) const override;

private:
    enum : int { Hour, Minute, Second, Half };
    int which(int part) const { return part == 2 && !has_seconds() ? Half : part; }
    Reason why_it_wont() const override { return problem(_time); }
    void begin_again() override;
    bool parse(const std::string &text, clocks::Time &to) const;
    Reason problem(const clocks::Time &time) const;
    void put(const clocks::Time &time);         // From a person
    TimeFieldOptions _options;
    clocks::Time _time{};
};
Ref<TimeField> time_field(lv_obj_t *parent, TimeFieldOptions options);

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
