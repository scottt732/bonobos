#include "../when.hpp"
#include "../letters.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// --- DaysField ----------------------------------------------------------------------------------------------------

DaysField::DaysField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, int count, About about)
    : Field(parent, std::move(id), std::move(label), what, width), _about(std::move(about)), _count(count)
{
    begin_again();
}

void DaysField::begin_again()
{
    Date first, last;
    const bool from = dates::parse(_about.first, _about.order, first), until = dates::parse(_about.last, _about.order, last);
    for (dates::Setting &day : _days) {         // Turning a year goes through those that can be right, if both ends are known
        day = {};
        day.set({});
        if (from && until && first.year <= last.year) {
            day.first_year = first.year;
            day.last_year = last.year;
            day.set({first.year, 1, 1});
        }
    }
}

// What isn't a date is as nothing there
void DaysField::start_with(const std::optional<std::string> &value)
{
    std::array<Date, 2> days;
    const bool is = parse(value.value_or(""), days);
    begins(value.has_value(), !is);
    if (is) {
        put(days);
    }
}

bool DaysField::parse(const std::string &text, std::array<Date, 2> &to) const
{
    if (_count == 1) {
        return dates::parse(text, _about.order, to[0]);
    }
    // 2026-12-24/2026-12-31. The first / that has a date at both sides, as one may be between the parts of a date
    for (size_t at = text.find('/'); at != std::string::npos; at = text.find('/', at + 1)) {
        std::array<Date, 2> both;
        if (dates::parse(without_spaces(text.substr(0, at)), _about.order, both[0]) && dates::parse(without_spaces(text.substr(at + 1)), _about.order, both[1])) {
            to = both;
            return true;
        }
    }
    return false;
}

const char *DaysField::problem(const std::array<Date, 2> &days) const
{
    Date first, last;
    for (int i = 0; i < _count; i++) {
        const Date &day = days[static_cast<size_t>(i)];
        if (dates::parse(_about.first, _about.order, first) && day < first) {
            return "too_early";
        }
        if (dates::parse(_about.last, _about.order, last) && last < day) {
            return "too_late";
        }
    }
    return _count > 1 && days[1] < days[0] ? "ends_before_it_begins" : nullptr;
}

static Reason reason_of(const char *id)
{
    return id ? because(id) : Reason{};
}

Reason DaysField::why_it_wont() const
{
    return reason_of(problem({_days[0].is, _days[1].is}));
}

Reason DaysField::why_not(const std::string &text) const
{
    std::array<Date, 2> days;
    if (text.empty()) {
        return no_value();
    }
    return reason_of(parse(text, days) ? problem(days) : _count == 1 ? "not_a_date" : "not_a_range");
}

void DaysField::put(const std::array<Date, 2> &days)
{
    for (size_t i = 0; i < days.size(); i++) {
        if (!has_value() || !(days[i] == _days[i].is)) {       // An app that says what it was told changes nothing: the 31st that was wanted still is
            _days[i].set(days[i]);
        }
    }
    has_one();
    invalidate();
    changed();
}

bool DaysField::set_value(const std::string &text)
{
    std::array<Date, 2> days;
    if (says_none(text)) {
        return true;
    }
    if (why_not(text) || !parse(text, days)) {
        return false;
    }
    put(days);
    return true;
}

void DaysField::hold_value(const std::string &text)
{
    std::array<Date, 2> days;
    if (text.empty()) {
        clear();
    } else if (parse(text, days)) {
        put(days);
    }
}

std::string DaysField::text() const
{
    return !has_value() ? std::string() : dates::text(day(0)) + (_count > 1 ? "/" + dates::text(day(1)) : "");
}

bool DaysField::take(const std::string &text)
{
    const std::string before = this->text();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (this->text() != before || !knew) {
        tell();
    }
    return true;
}

void DaysField::begin_with_today()
{
    Date today;
    if (!has_value() && dates::parse(_about.today, _about.order, today)) {
        _days[0].set(today);
        _days[1].set(today);
    }
    has_one();
}

void DaysField::change(int part, int steps, int)
{
    const std::string before = text();
    begin_with_today();
    _days[static_cast<size_t>(part / 3)].turn(what(part), steps);
    if (text() != before) {
        invalidate();
        changed();
        tell();
    }
}

Field::Typed DaysField::enter_part(int part, const std::string &run)
{
    const std::string before = text();
    dates::Setting to = _days[static_cast<size_t>(part / 3)];
    const int came = to.type(what(part), run);
    if (came < 0) {
        return Typed::Refused;
    }
    if (what(part) != 'y' || came > 0) {        // A year isn't one before it has all its digits
        begin_with_today();
        _days[static_cast<size_t>(part / 3)].type(what(part), run);
    }
    if (text() != before) {
        changed();
        tell();
    }
    return came ? Typed::Full : Typed::More;
}

void DaysField::empty_part(int part)
{
    if (what(part) != 'y' && has_value()) {
        change(part, 1 - _days[static_cast<size_t>(part / 3)].value(what(part)), -1);
    }
}

std::vector<Field::Piece> DaysField::pieces(bool open) const
{
    std::vector<Piece> all;
    for (int part = 0; part < parts(); part++) {
        const bool year = what(part) == 'y';
        if (part) {
            all.push_back({part % 3 ? std::string(1, dates::separator_of(_about.order)) : "-", part, 0});
            all.back().pad = part % 3 ? -1 : 8;
        }
        const std::string number = std::to_string(_days[static_cast<size_t>(part / 3)].value(what(part)));
        const size_t digits = year ? 4 : 2;
        const bool typing = open && part == dialed() && !run().empty();         // Which may not be a year yet
        std::string text = typing ? run() : !has_value() ? std::string(digits, '-') : std::string(digits - std::min(digits, number.size()), '0') + number;
        all.push_back({std::move(text), part, 1, static_cast<int>(digits)});
    }
    return all;
}

bool DaysField::number_of(int part, Affordance &to) const
{
    const dates::Setting &day = _days[static_cast<size_t>(part / 3)];
    const char one = what(part);
    to.value = static_cast<float>(day.value(one));
    to.min = static_cast<float>(day.least(one));
    to.max = static_cast<float>(day.most(one));
    to.unit = std::string(_count == 1 ? "-" : part < 3 ? "-from-" : "-until-") + (one == 'd' ? "day" : one == 'm' ? "month" : "year");
    return true;
}

std::string DaysField::part_name(int part, const std::string &) const
{
    const char one = what(part);
    const std::string name = word(one == 'd' ? "part_day" : one == 'm' ? "part_month" : "part_year");
    return _count == 1 ? name : word(part < 3 ? "part_from" : "part_until", {{"part", name}});
}

// --- DateField ----------------------------------------------------------------------------------------------------

DateField::DateField(lv_obj_t *parent, DateFieldOptions options)
    : DaysField(parent, options.id, options.label, "date", options.width, 1, {options.order, options.first, options.last, options.today}), _options(std::move(options))
{
    start_with(_options.value);
}

std::string DateField::note() const
{
    static const char *const days[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday"};
    if (!has_value()) {
        return {};
    }
    const std::string weekday = word(days[weekday_of(day(0))]);
    return !_options.week ? weekday : word("weekday_and_week", {{"weekday", weekday}, {"week", std::to_string(dates::week_of(day(0), _options.first_weekday).week)}});
}

Ref<DateField> date_field(lv_obj_t *parent, DateFieldOptions options)
{
    return make_field<DateField>(parent, std::move(options));
}

// --- DateRange ----------------------------------------------------------------------------------------------------

DateRange::DateRange(lv_obj_t *parent, DateRangeOptions options)
    : DaysField(parent, options.id, options.label, "dates", options.width, 2, {options.order, options.first, options.last, options.today}), _options(std::move(options))
{
    start_with(_options.value);
}

int DateRange::days() const
{
    return !has_value() ? 0 : LV_MAX(0, dates::days_between(day(0), day(1)) + 1);
}

std::string DateRange::note() const
{
    return !has_value() ? std::string() : word("days_long", {{"n", std::to_string(days())}});
}

Ref<DateRange> date_range(lv_obj_t *parent, DateRangeOptions options)
{
    return make_field<DateRange>(parent, std::move(options));
}

// --- DurationField ------------------------------------------------------------------------------------------------

DurationField::DurationField(lv_obj_t *parent, DurationFieldOptions options) : Field(parent, options.id, options.label, "duration", options.width), _options(std::move(options))
{
    hold_value(_options.value.text());
    begins(_options.value.known(), _options.value.is_empty());
}

Reason DurationField::problem(int seconds) const
{
    return seconds < _options.min ? because("too_short") : _options.max && seconds > _options.max ? because("too_long") : Reason{};
}

// As a text with its parts, or as the number of seconds: a : tells them apart
static bool parse_length(const std::string &text, const DurationFieldOptions &options, int &to)
{
    if (text.find(':') != std::string::npos) {
        return lengths::parse(text, options.days, options.seconds, to);
    }
    if (text.empty() || text.size() > 8 || text.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    const int seconds = std::stoi(text);
    if (seconds > lengths::longest(options.days, options.seconds) || (!options.seconds && seconds % 60)) {
        return false;
    }
    to = seconds;
    return true;
}

Reason DurationField::why_not(const std::string &text) const
{
    int seconds = 0;
    return text.empty() ? no_value() : parse_length(text, _options, seconds) ? problem(seconds) : because("not_a_duration");
}

void DurationField::hold_value(const std::string &text)
{
    if (text.empty()) {
        clear();
    } else if (parse_length(text, _options, _seconds)) {
        has_one();
        invalidate();
        changed();
    }
}

bool DurationField::set_value(FieldNumber seconds)
{
    if (!seconds.is_number()) {
        return seconds.known() ? says_none({}) : (set_unknown(), true);
    }
    if (seconds < 0 || why_not(seconds.text())) {
        return false;
    }
    hold_value(seconds.text());
    return true;
}

bool DurationField::take(const std::string &text)
{
    const FieldNumber before = value();
    if (why_not(text)) {
        return false;
    }
    hold_value(text);
    if (!value().is(before)) {
        call(_options.on_change, value(), is_valid());
    }
    return true;
}

int DurationField::most(int part) const
{
    const int one = which(part);
    return one == 0 ? lengths::MOST_DAYS : one == 1 ? (_options.days ? 23 : lengths::MOST_HOURS) : 59;
}

int DurationField::of(int part) const
{
    const lengths::Parts parts = lengths::split(_seconds, _options.days);
    const int all[] = {parts.days, parts.hours, parts.minutes, parts.seconds};
    return all[which(part)];
}

void DurationField::put(int part, int to)
{
    static const int each[] = {86400, 3600, 60, 1};
    if (const int by = (to - of(part)) * each[which(part)]; by || !has_value()) {
        _seconds += by;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value(), is_valid());
    }
}

void DurationField::change(int part, int steps, int)
{
    put(part, turned_by(of(part), steps, most(part) + 1));
}

Field::Typed DurationField::enter_part(int part, const std::string &run)
{
    if (run.empty() || run.size() > 2 || run.find_first_not_of("0123456789") != std::string::npos || std::stoi(run) > most(part)) {
        return Typed::Refused;
    }
    const int typed = std::stoi(run);
    put(part, typed);
    return run.size() == 2 || typed * 10 > most(part) ? Typed::Full : Typed::More;
}

std::vector<Field::Piece> DurationField::pieces(bool) const
{
    std::vector<Piece> all;
    for (int part = 0; part < parts(); part++) {
        if (part) {
            all.push_back({":", part, 0});
        }
        const int value = of(part);
        all.push_back({!has_value() ? "--" : (value < 10 ? "0" : "") + std::to_string(value), part, 1, 2});
    }
    return all;
}

std::string DurationField::note() const
{
    static const char *const all[] = {"days", "hours", "minutes", "seconds"};
    return focused_stop() < 0 ? std::string() : word(all[which(dialed())]);
}

bool DurationField::number_of(int part, Affordance &to) const
{
    static const char *const all[] = {"-days", "-hours", "-minutes", "-seconds"};
    to.value = static_cast<float>(of(part));
    to.min = 0;
    to.max = static_cast<float>(most(part));
    to.unit = all[which(part)];
    return true;
}

std::string DurationField::part_name(int part, const std::string &) const
{
    static const char *const all[] = {"part_days", "part_hours", "part_minutes", "part_seconds"};
    return word(all[which(part)]);
}

Ref<DurationField> duration_field(lv_obj_t *parent, DurationFieldOptions options)
{
    return make_field<DurationField>(parent, std::move(options));
}

// --- TimeField ----------------------------------------------------------------------------------------------------

TimeField::TimeField(lv_obj_t *parent, TimeFieldOptions options) : Field(parent, options.id, options.label, "time", options.width), _options(std::move(options))
{
    begin_again();
    clocks::Time time;
    const bool is = parse(_options.value.value_or(""), time) && (time.second >= 0 || _options.step >= 60);
    _time = is ? time : _time;
    begins(_options.value.has_value(), !is);
}

void TimeField::begin_again()
{
    clocks::Time first;
    _time = clocks::parse(_options.first, first) ? first : clocks::Time{};
    _time.second = _options.step >= 60 ? -1 : LV_MAX(0, _time.second);
}

// With twelve also "6:45 PM", in the kit's words or in those letters
bool TimeField::parse(const std::string &text, clocks::Time &to) const
{
    if (clocks::parse(text, to)) {
        return true;
    }
    for (int half = 0; half < 2 && _options.twelve; half++) {
        for (const std::string &word : {arx::word(half ? "pm" : "am"), std::string(half ? "pm" : "am")}) {
            if (text.size() <= word.size() || letters::upper(text.substr(text.size() - word.size())) != letters::upper(word)) {
                continue;
            }
            clocks::Time time;
            if (clocks::parse(without_spaces(text.substr(0, text.size() - word.size())), time) && time.hour >= 1 && time.hour <= 12) {
                time.hour = time.hour % 12 + 12 * half;
                to = time;
                return true;
            }
        }
    }
    return false;
}

static std::string time_text(const clocks::Time &time)
{
    const auto two = [](int number) { return (number < 10 ? "0" : "") + std::to_string(number); };
    return two(time.hour) + ":" + two(time.minute) + (time.second < 0 ? "" : ":" + two(time.second));
}

std::string TimeField::value() const
{
    return has_value() ? time_text(_time) : std::string();
}

static int seconds_in(const clocks::Time &time)
{
    return time.hour * 3600 + time.minute * 60 + LV_MAX(0, time.second);
}

Reason TimeField::problem(const clocks::Time &time) const
{
    clocks::Time first, last;
    if (clocks::parse(_options.first, first) && seconds_in(time) < seconds_in(first)) {
        return because("too_early");
    }
    return clocks::parse(_options.last, last) && seconds_in(time) > seconds_in(last) ? because("too_late") : Reason{};
}

Reason TimeField::why_not(const std::string &text) const
{
    clocks::Time time;
    if (text.empty()) {
        return no_value();
    }
    return !parse(text, time) || (time.second >= 0) != has_seconds() ? because("not_a_time") : problem(time);
}

bool TimeField::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    if (why_not(text)) {
        return false;
    }
    hold_value(text);
    return true;
}

// Seconds that a value has are shown and given back, whatever the step. One without them isn't a time where they are asked for: nobody said that it is on the minute
void TimeField::hold_value(const std::string &text)
{
    clocks::Time time;
    if (text.empty()) {
        clear();
    } else if (parse(text, time) && (time.second >= 0 || _options.step >= 60)) {
        const bool other = (time.second >= 0) != has_seconds();
        _time = time;
        has_one();
        other ? resize() : invalidate();
        changed();
    }
}

bool TimeField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value(), is_valid());
    }
    return true;
}

void TimeField::put(const clocks::Time &time)
{
    if (!(time == _time) || !has_value()) {
        _time = time;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value(), is_valid());
    }
}

void TimeField::change(int part, int steps, int)
{
    clocks::Time to = _time;
    switch (which(part)) {
    case Hour: to.hour = turned_by(to.hour, steps, 24); break;
    case Minute: to.minute = turned_by(to.minute, steps, 60); break;
    case Second: to.second = turned_by(to.second, steps, 60); break;
    default: to.hour = turned_by(to.hour, steps % 2 * 12, 24); break;
    }
    put(to);
}

Field::Typed TimeField::enter_part(int part, const std::string &run)
{
    const int one = which(part);
    if (one == Half || run.empty() || run.size() > 2 || run.find_first_not_of("0123456789") != std::string::npos) {
        return Typed::Refused;
    }
    const bool of_twelve = one == Hour && _options.twelve;
    const int typed = std::stoi(run), most = one != Hour ? 59 : of_twelve ? 12 : 23;
    if (typed > most || (of_twelve && typed == 0 && run.size() == 2)) {
        return Typed::Refused;
    }
    if (of_twelve && typed == 0) {
        return Typed::More;                     // 0 and then a digit
    }
    clocks::Time to = _time;
    (one == Hour ? to.hour : one == Minute ? to.minute : to.second) = of_twelve ? typed % 12 + (to.hour >= 12 ? 12 : 0) : typed;
    put(to);
    return run.size() == 2 || typed * 10 > most ? Typed::Full : Typed::More;
}

// An A or a P says which half of the day, wherever the dial is
void TimeField::enter_letter(const std::string &letter)
{
    const std::string big = letters::upper(letter);
    const auto begins_word = [&](const char *id) { return letters::upper(word(id)).compare(0, big.size(), big) == 0; };
    const bool same = letters::upper(word("am")).compare(0, big.size(), letters::upper(word("pm")), 0, big.size()) == 0;
    const bool am = big == "A" || (!same && begins_word("am")), pm = big == "P" || (!same && begins_word("pm"));
    if (!_options.twelve || big.empty() || (big[0] >= '0' && big[0] <= '9') || am == pm) {
        Field::enter_letter(letter);
        return;
    }
    const Ref<Field> self(this);
    clocks::Time to = _time;
    to.hour = to.hour % 12 + (pm ? 12 : 0);
    put(to);
    if (self) {
        go_to(parts() - 1);
    }
}

// Zero, or twelve where there is no zero. Which half of the day it is stays
void TimeField::empty_part(int part)
{
    clocks::Time to = _time;
    switch (which(part)) {
    case Hour: to.hour = _options.twelve && to.hour >= 12 ? 12 : 0; break;
    case Minute: to.minute = 0; break;
    case Second: to.second = 0; break;
    default: return;
    }
    put(to);
}

std::vector<Field::Piece> TimeField::pieces(bool) const
{
    std::vector<Piece> all;
    const bool there = has_value();
    for (int part = 0; part < parts(); part++) {
        const int one = which(part);
        if (one == Half) {
            all.push_back({there ? word(_time.hour < 12 ? "am" : "pm") : "--", part, 1});
            all.back().pad = 8;
            continue;
        }
        if (part) {
            all.push_back({":", part, 0});
        }
        const int number = one == Hour ? (_options.twelve ? clocks::hour_of_twelve(_time.hour) : _time.hour) : one == Minute ? _time.minute : _time.second;
        all.push_back({!there ? "--" : (number < 10 && !(one == Hour && _options.twelve) ? "0" : "") + std::to_string(number), part, 1, 2});
    }
    return all;
}

std::string TimeField::note() const
{
    static const char *const all[] = {"hours", "minutes", "seconds"};
    return focused_stop() < 0 || which(dialed()) == Half ? std::string() : word(all[which(dialed())]);
}

// The hours of all of the day, also with twelve: which half it is follows from that
bool TimeField::number_of(int part, Affordance &to) const
{
    static const char *const all[] = {"-hour", "-minute", "-second"};
    const int one = which(part);
    if (one == Half) {
        return false;
    }
    to.value = static_cast<float>(one == Hour ? _time.hour : one == Minute ? _time.minute : _time.second);
    to.min = 0;
    to.max = one == Hour ? 23 : 59;
    to.unit = all[one];
    return true;
}

std::string TimeField::part_name(int part, const std::string &) const
{
    static const char *const all[] = {"part_hours", "part_minutes", "part_seconds"};
    return word(all[which(part)]);
}

Ref<TimeField> time_field(lv_obj_t *parent, TimeFieldOptions options)
{
    return make_field<TimeField>(parent, std::move(options));
}

// --- Counting -----------------------------------------------------------------------------------------------------

std::string spoken_length(int seconds)
{
    const lengths::Parts parts = lengths::split(LV_MAX(0, seconds), seconds >= 86400);
    std::vector<std::string> all;
    for (const auto &[id, count] : std::vector<std::pair<const char *, int>>{{"n_days", parts.days}, {"n_hours", parts.hours}, {"n_minutes", parts.minutes}, {"n_seconds", parts.seconds}}) {
        if (count) {
            all.push_back(word(id, {{"n", std::to_string(count)}}));
        }
    }
    return all.empty() ? word("n_seconds", {{"n", "0"}}) : joined(all);
}

Counting::Counting(lv_obj_t *parent, std::string label, Clock clock, int64_t elapsed, bool running)
    : Component(parent, {}, std::move(label)), _clock(std::move(clock)), _gone(LV_MAX(static_cast<int64_t>(0), elapsed)), _since(_clock ? _clock() : 0), _running(running)
{
    _timer = lv_timer_create([](lv_timer_t *timer) { static_cast<Counting *>(lv_timer_get_user_data(timer))->tick(); }, 100, this);
}

Counting::~Counting()
{
    lv_timer_delete(_timer);
}

int64_t Counting::elapsed() const
{
    return _gone + (_running ? LV_MAX(static_cast<int64_t>(0), clock() - _since) : 0);
}

void Counting::start()
{
    if (!_running) {
        _running = true;
        _since = clock();
        invalidate();
    }
}

void Counting::stop()
{
    _gone = elapsed();
    _running = false;
    invalidate();
}

void Counting::reset()
{
    _gone = 0;
    _since = clock();
    tick();
}

void Counting::tick()
{
    const std::string now = time();
    if (now != _drawn) {
        _drawn = now;
        invalidate();
    }
    ticked();
}

// --- Countdown ----------------------------------------------------------------------------------------------------

Countdown::Countdown(lv_obj_t *parent, CountdownOptions options)
    : Counting(parent, options.label, std::move(options.clock), options.elapsed, options.running), _options(std::move(options)), _done(_options.elapsed >= _options.length)
{
}

int64_t Countdown::remaining() const
{
    return LV_MAX(static_cast<int64_t>(0), _options.length - elapsed());
}

void Countdown::set_length(int64_t ms)
{
    _options.length = LV_MAX(static_cast<int64_t>(0), ms);
    tick();
}

void Countdown::ticked()
{
    invalidate();                               // The ring moves between two seconds, too
    if (remaining() > 0) {
        _done = false;
    } else if (!_done) {
        _done = true;
        call(_options.on_done);
    }
}

std::string Countdown::reads() const
{
    const int64_t left = remaining();
    return joined({label(), left ? word("time_left", {{"time", spoken_length(static_cast<int>((left + 999) / 1000))}}) : word("time_over"), running() || !left ? std::string() : word("paused")});
}

Extent Countdown::measure(int)
{
    const int size = _options.size ? _options.size : theme().metrics.tiny ? 50 : theme().px(200);
    return {size, size};
}

void Countdown::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int size = bounds().w, middle = size / 2, width = tiny ? 3 : LV_MAX(4, size * 7 / 100);
    const float share = _options.length > 0 ? static_cast<float>(remaining()) / static_cast<float>(_options.length) : 0;
    const Tone tone = running() ? _options.tone : Tone::Neutral;
    p.arc_track(middle, middle, middle - 1, width, 0, 360, 0, share, t.skin.one_bit() ? 0xFFFFFF : readable(tone_color(t, tone), behind(), 3));
    const std::string words = time();
    const int inner = (size - 2 * width) * 9 / 10;
    const Face *face = tiny ? &t.fonts.small : &t.fonts.display;
    for (const Face *smaller : {&t.fonts.title, &t.fonts.text, &t.fonts.small}) {
        face = text_width(*face, words) > inner ? smaller : face;
    }
    const bool named = !label().empty() && !tiny && size >= t.px(150);
    const int high = face->cap + (named ? t.px(16) + t.fonts.small.cap : 0), top = middle - high / 2;
    p.text(*face, words, {middle - inner / 2, top, inner, face->cap}, Align::Center, running() ? t.colors().background.on : readable(t.colors().muted, behind()));
    if (named) {
        const int below = top + face->cap + t.px(16), wide = inner * 8 / 10;
        p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {middle - wide / 2, below, wide, t.fonts.small.cap}, Align::Center, readable(t.colors().muted, behind()));
    }
}

Ref<Countdown> countdown(lv_obj_t *parent, CountdownOptions options)
{
    return make<Countdown>(parent, std::move(options));
}

// --- Stopwatch ----------------------------------------------------------------------------------------------------

Stopwatch::Stopwatch(lv_obj_t *parent, StopwatchOptions options) : Counting(parent, options.label, std::move(options.clock), options.elapsed, options.running), _options(std::move(options))
{
    set_width(_options.width);
}

std::string Stopwatch::reads() const
{
    return joined({label(), spoken_length(static_cast<int>(elapsed() / 1000)), running() ? std::string() : word("paused")});
}

Extent Stopwatch::measure(int width)
{
    const Theme &t = theme();
    const Face &face = t.metrics.tiny ? t.fonts.title : t.fonts.display;
    if (width == NATURAL) {                     // For hours as well, so that nothing moves when they come
        width = LV_MIN(LV_MAX(text_width(face, _options.tenths ? "0:00:00.0" : "0:00:00"), text_width(t.fonts.small, label())) + 8, t.metrics.column());
    }
    return {width, face.cap + 2 + (label().empty() ? 0 : t.fonts.small.cap + (t.metrics.tiny ? 3 : t.px(14)))};
}

void Stopwatch::paint(Painter &p)
{
    const Theme &t = theme();
    const uint32_t muted = readable(t.colors().muted, behind());
    int top = 1;
    if (!label().empty()) {
        p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {0, 1, bounds().w, t.fonts.small.cap}, Align::Center, muted);
        top += t.fonts.small.cap + (t.metrics.tiny ? 3 : t.px(14));
    }
    // Each digit in the middle of as much room as the widest needs, so that they stand still
    const std::string words = time();
    const Face *face = t.metrics.tiny ? &t.fonts.title : &t.fonts.display;
    int digit = 0, all = 0;
    for (const Face *one : {face, &t.fonts.title, &t.fonts.text, &t.fonts.small}) {
        face = one;
        digit = 0;
        for (char letter = '0'; letter <= '9'; letter++) {
            digit = LV_MAX(digit, text_width(*face, &letter, 1));
        }
        all = 0;
        for (const char letter : words) {
            all += letter >= '0' && letter <= '9' ? digit : text_width(*face, &letter, 1) + 2;
        }
        if (all <= bounds().w) {
            break;
        }
    }
    int x = (bounds().w - all) / 2;
    for (const char letter : words) {
        const int wide = letter >= '0' && letter <= '9' ? digit : text_width(*face, &letter, 1) + 2;
        p.text(*face, std::string(1, letter), {x, top, wide + 2, face->cap}, Align::Center, running() ? t.colors().background.on : muted);
        x += wide;
    }
}

Ref<Stopwatch> stopwatch(lv_obj_t *parent, StopwatchOptions options)
{
    return make<Stopwatch>(parent, std::move(options));
}

} // namespace arx
