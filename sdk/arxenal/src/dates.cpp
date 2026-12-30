#include "../dates.hpp"
#include "../numbers.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace arx {

static int around(int value, int count)
{
    const int rest = value % count;
    return rest < 0 ? rest + count : rest;
}

int days_in(int year, int month)
{
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return days[static_cast<size_t>(around(month - 1, 12))] + (month == 2 && leap ? 1 : 0);
}

int weekday_of(const Date &date)
{
    int days = date.day;
    for (int month = 1; month < date.month; month++) {
        days += days_in(date.year, month);
    }
    const int before = date.year - 1;
    return around(before + before / 4 - before / 100 + before / 400 + days, 7);
}

Date days_after(Date date, int days)
{
    date.day += days;
    while (date.day < 1) {
        if (--date.month < 1) {
            date.month = 12;
            date.year--;
        }
        date.day += days_in(date.year, date.month);
    }
    while (date.day > days_in(date.year, date.month)) {
        date.day -= days_in(date.year, date.month);
        if (++date.month > 12) {
            date.month = 1;
            date.year++;
        }
    }
    return date;
}

namespace dates {

bool is_leap(int year)
{
    return days_in(year, 2) == 29;
}

bool exists(const Date &date)
{
    return date.year >= 1 && date.year <= LAST_YEAR && date.month >= 1 && date.month <= 12 && date.day >= 1 && date.day <= days_in(date.year, date.month);
}

std::string text(const Date &date)
{
    char text[40];
    snprintf(text, sizeof(text), "%04d-%02d-%02d", date.year, date.month, date.day);
    return text;
}

// Digits only, and at most so many. -1 if it isn't that
static int number(const std::string &text, size_t most)
{
    if (text.empty() || text.size() > most || text.find_first_not_of("0123456789") != std::string::npos) {
        return -1;
    }
    return atoi(text.c_str());
}

const char *parts_of(DateOrder order)
{
    static const char *const all[] = {"dmy", "mdy", "ymd"};
    return all[static_cast<int>(order)];
}

char separator_of(DateOrder order)
{
    return "./-"[static_cast<int>(order)];
}

bool parse(const std::string &text, DateOrder order, Date &to)
{
    const size_t first = text.find_first_not_of("0123456789");
    if (first == std::string::npos || !strchr("./- ", text[first])) {
        return false;
    }
    const size_t second = text.find(text[first], first + 1);
    if (second == std::string::npos) {
        return false;
    }
    const std::string all[] = {text.substr(0, first), text.substr(first + 1, second - first - 1), text.substr(second + 1)};
    const char *parts = all[0].size() == 4 && text[first] == '-' ? "ymd" : parts_of(order);
    Date date;
    for (int i = 0; i < 3; i++) {
        const bool year = parts[i] == 'y';
        const int value = year && all[i].size() != 4 ? -1 : number(all[i], year ? 4 : 2);
        (year ? date.year : parts[i] == 'm' ? date.month : date.day) = value;
    }
    if (!exists(date)) {
        return false;
    }
    to = date;
    return true;
}

// Since the first day of the year 1
static int days_until(const Date &date)
{
    const int before = date.year - 1;
    return before * 365 + before / 4 - before / 100 + before / 400 + day_of_year(date);
}

int day_of_year(const Date &date)
{
    int days = date.day;
    for (int month = 1; month < date.month; month++) {
        days += days_in(date.year, month);
    }
    return days;
}

int days_between(const Date &from, const Date &to)
{
    return days_until(to) - days_until(from);
}

Date months_after(const Date &date, int months)
{
    const int all = date.year * 12 + date.month - 1 + months;
    Date to = {all / 12, all % 12 + 1, date.day};
    to.day = std::min(to.day, days_in(to.year, to.month));
    return to;
}

// Where the first week of a year begins, as a day of that year, from 1. 0 is the last day of the year before
static int first_week(int year, int first_weekday, int least)
{
    const int into = around(weekday_of({year, 1, 1}) - first_weekday, 7);       // Days of that week before the year began
    return 7 - into >= least ? 1 - into : 8 - into;
}

Week week_of(const Date &date, int first_weekday, int least)
{
    least = least > 0 ? least : first_weekday == 1 ? 4 : 1;
    const int day = day_of_year(date), length = is_leap(date.year) ? 366 : 365;
    if (day < first_week(date.year, first_weekday, least)) {
        const int before = is_leap(date.year - 1) ? 366 : 365;
        return {date.year - 1, (day + before - first_week(date.year - 1, first_weekday, least)) / 7 + 1};
    }
    if (day - length >= first_week(date.year + 1, first_weekday, least)) {
        return {date.year + 1, 1};
    }
    return {date.year, (day - first_week(date.year, first_weekday, least)) / 7 + 1};
}

void Setting::set(const Date &to)
{
    is = to;
    wanted = to.day;
}

void Setting::fit()
{
    is.day = std::min(wanted, days_in(is.year, is.month));
}

void Setting::turn(char part, int steps)
{
    const int from = least(part), count = most(part) - from + 1, to = from + around(around(value(part) - from, count) + steps % count, count);
    if (part == 'd') {
        wanted = is.day = to;
    } else {
        (part == 'm' ? is.month : is.year) = to;
        fit();
    }
}

int Setting::type(char part, const std::string &run)
{
    const size_t digits = part == 'y' ? 4 : 2;
    const int typed = number(run, digits), end = part == 'd' ? 31 : part == 'm' ? 12 : last_year;
    if (typed < 0 || typed > end || (run.size() == digits && typed < least(part))) {
        return -1;
    }
    if (part == 'y') {
        if (run.size() == digits) {
            is.year = typed;
            fit();
        }
        return run.size() == digits;
    }
    if (typed > 0) {
        (part == 'd' ? wanted : is.month) = typed;      // The month may still come that has a 31st
        fit();
    }
    return run.size() == digits || typed * 10 > end;
}

} // namespace dates

namespace lengths {

int longest(bool days, bool seconds)
{
    return together({days ? MOST_DAYS : 0, days ? 23 : MOST_HOURS, 59, seconds ? 59 : 0});
}

Parts split(int seconds, bool days)
{
    Parts parts;
    parts.seconds = seconds % 60;
    parts.minutes = seconds / 60 % 60;
    parts.hours = seconds / 3600;
    if (days) {
        parts.days = parts.hours / 24;
        parts.hours %= 24;
    }
    return parts;
}

int together(const Parts &parts)
{
    return ((parts.days * 24 + parts.hours) * 60 + parts.minutes) * 60 + parts.seconds;
}

std::string text(int seconds, bool days, bool with_seconds)
{
    const Parts parts = split(seconds, days);
    char text[60];
    int at = days ? snprintf(text, sizeof(text), "%d:%02d:%02d", parts.days, parts.hours, parts.minutes) : snprintf(text, sizeof(text), "%d:%02d", parts.hours, parts.minutes);
    if (with_seconds) {
        snprintf(text + at, sizeof(text) - static_cast<size_t>(at), ":%02d", parts.seconds);
    }
    return text;
}

bool parse(const std::string &text, bool days, bool with_seconds, int &to)
{
    std::vector<std::string> all(1);
    for (const char letter : text) {
        if (letter == ':') {
            all.emplace_back();
        } else {
            all.back() += letter;
        }
    }
    const size_t count = 2 + (days ? 1 : 0) + (with_seconds ? 1 : 0);
    if (all.size() != count) {
        return false;
    }
    Parts parts;
    int *const each[] = {&parts.days, &parts.hours, &parts.minutes, &parts.seconds};
    const int most[] = {MOST_DAYS, days ? 23 : MOST_HOURS, 59, 59};
    for (size_t i = 0; i < count; i++) {
        const size_t which = i + (days ? 0 : 1);
        const int value = dates::number(all[i], 2);
        if (value < 0 || value > most[which] || (i > 0 && all[i].size() != 2)) {
            return false;
        }
        *each[which] = value;
    }
    to = together(parts);
    return true;
}

bool of_value(const std::string &text, int &to)
{
    const size_t end = text.find(':');
    const int hours = end == std::string::npos ? -1 : dates::number(text.substr(0, end), 4);
    if (hours < 0 || hours > MOST_DAYS * 24 + 23 || (text[0] == '0' && end > 1) || !parse("0" + text.substr(end), false, true, to)) {
        return false;
    }
    to += hours * 3600;
    return true;
}

std::string shown(int64_t ms, bool tenths, bool up)
{
    const int64_t each = tenths ? 100 : 1000, all = (std::max<int64_t>(0, ms) + (up ? each - 1 : 0)) / each;
    const int64_t seconds = tenths ? all / 10 : all;
    const std::string minutes = seconds >= 3600 ? digits(seconds / 3600) + ":" + digits(seconds / 60 % 60, 2) : digits(seconds / 60);
    return minutes + ":" + digits(seconds % 60, 2) + (tenths ? "." + digits(all % 10) : "");
}

} // namespace lengths

} // namespace arx
