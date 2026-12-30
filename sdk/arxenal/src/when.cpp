#include "../when.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// --- DaysField ----------------------------------------------------------------------------------------------------

DaysField::DaysField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, int count, About about)
    : Field(parent, std::move(id), std::move(label), what, width), _about(std::move(about)), _count(count)
{
    Date first, last;
    const bool from = dates::parse(_about.first, _about.order, first), until = dates::parse(_about.last, _about.order, last);
    for (dates::Setting &day : _days) {         // Turning a year goes through those that can be right, if both ends are known
        day.set({});
        if (from && until && first.year <= last.year) {
            day.first_year = first.year;
            day.last_year = last.year;
            day.set({first.year, 1, 1});
        }
    }
    _empty = _about.allow_empty;
}

// One that is given `required` may be empty, too: then it says so
static bool may_be_empty(bool allow, bool required)
{
    return allow || required;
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

Reason DaysField::why_not() const
{
    if (_empty) {
        return required() || !_about.allow_empty ? because("required") : Reason{};
    }
    return reason_of(problem({_days[0].is, _days[1].is}));
}

Reason DaysField::why_not(const std::string &text) const
{
    std::array<Date, 2> days;
    if (text.empty()) {
        return required() || !_about.allow_empty ? because("required") : Reason{};
    }
    return reason_of(parse(text, days) ? problem(days) : _count == 1 ? "not_a_date" : "not_a_range");
}

void DaysField::put(const std::array<Date, 2> &days, bool empty)
{
    for (size_t i = 0; i < days.size() && !empty; i++) {
        if (_empty || !(days[i] == _days[i].is)) {       // An app that says what it was told changes nothing: the 31st that was wanted still is
            _days[i].set(days[i]);
        }
    }
    _empty = empty;
    invalidate();
    changed();
}

bool DaysField::set_value(const std::string &text)
{
    std::array<Date, 2> days;
    if (why_not(text) || (!text.empty() && !parse(text, days))) {
        return false;
    }
    put(days, text.empty());
    return true;
}

void DaysField::hold_value(const std::string &text)
{
    std::array<Date, 2> days;
    if (text.empty() ? may_be_empty(_about.allow_empty, required()) : parse(text, days)) {
        put(days, text.empty());
    }
}

std::string DaysField::text() const
{
    return _empty ? std::string() : dates::text(day(0)) + (_count > 1 ? "/" + dates::text(day(1)) : "");
}

bool DaysField::take(const std::string &text)
{
    const std::string before = this->text();
    if (!set_value(text)) {
        return false;
    }
    if (this->text() != before) {
        tell();
    }
    return true;
}

void DaysField::begin_with_today()
{
    Date today;
    if (_empty && dates::parse(_about.today, _about.order, today)) {
        _days[0].set(today);
        _days[1].set(today);
    }
    _empty = false;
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
    if (what(part) != 'y' && !_empty) {
        change(part, 1 - _days[static_cast<size_t>(part / 3)].value(what(part)), -1);
    }
}

std::vector<Field::Piece> DaysField::pieces(bool open) const
{
    std::vector<Piece> all;
    for (int part = 0; part < stops(); part++) {
        const bool year = what(part) == 'y';
        if (part) {
            all.push_back({part % 3 ? std::string(1, dates::separator_of(_about.order)) : "-", part, 0});
            all.back().pad = part % 3 ? -1 : 8;
        }
        const std::string number = std::to_string(_days[static_cast<size_t>(part / 3)].value(what(part)));
        const size_t digits = year ? 4 : 2;
        const bool typing = open && part == dialed() && !run().empty();         // Which may not be a year yet
        std::string text = typing ? run() : _empty ? std::string(digits, '-') : std::string(digits - std::min(digits, number.size()), '0') + number;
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
    : DaysField(parent, options.id, options.label, "date", options.width, 1, {options.order, options.first, options.last, options.today, options.allow_empty || options.required}), _options(std::move(options))
{
    hold_value(_options.value);
}

std::string DateField::note() const
{
    static const char *const days[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday"};
    if (is_empty()) {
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
    : DaysField(parent, options.id, options.label, "dates", options.width, 2, {options.order, options.first, options.last, options.today, options.allow_empty || options.required}), _options(std::move(options))
{
    hold_value(_options.value);
}

int DateRange::days() const
{
    return is_empty() ? 0 : LV_MAX(0, dates::days_between(day(0), day(1)) + 1);
}

std::string DateRange::note() const
{
    return is_empty() ? std::string() : word("days_long", {{"n", std::to_string(days())}});
}

Ref<DateRange> date_range(lv_obj_t *parent, DateRangeOptions options)
{
    return make_field<DateRange>(parent, std::move(options));
}

// --- DurationField ------------------------------------------------------------------------------------------------

DurationField::DurationField(lv_obj_t *parent, DurationFieldOptions options) : Field(parent, options.id, options.label, "duration", options.width), _options(std::move(options))
{
    hold_value(std::to_string(_options.value));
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
    return parse_length(text, _options, seconds) ? problem(seconds) : because("not_a_duration");
}

void DurationField::hold_value(const std::string &text)
{
    if (parse_length(text, _options, _seconds)) {
        invalidate();
        changed();
    }
}

bool DurationField::set_value(int seconds)
{
    if (seconds < 0 || why_not(std::to_string(seconds))) {
        return false;
    }
    hold_value(std::to_string(seconds));
    return true;
}

bool DurationField::take(const std::string &text)
{
    const int before = _seconds;
    if (why_not(text)) {
        return false;
    }
    hold_value(text);
    if (_seconds != before) {
        call(_options.on_change, _seconds, is_valid());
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
    if (const int by = (to - of(part)) * each[which(part)]) {
        _seconds += by;
        invalidate();
        changed();
        call(_options.on_change, _seconds, is_valid());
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
    for (int part = 0; part < stops(); part++) {
        if (part) {
            all.push_back({":", part, 0});
        }
        const int value = of(part);
        all.push_back({(value < 10 ? "0" : "") + std::to_string(value), part, 1, 2});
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
