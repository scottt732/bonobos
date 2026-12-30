#pragma once

#include <cstdint>
#include <string>

// Days and lengths of time as numbers and text
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit, and none of it asks what time it is.
struct Date {
    int year = 2000, month = 1, day = 1;
    bool operator==(const Date &other) const { return year == other.year && month == other.month && day == other.day; }
    bool operator!=(const Date &other) const { return !(*this == other); }
    bool operator<(const Date &other) const { return year != other.year ? year < other.year : month != other.month ? month < other.month : day < other.day; }
};
int days_in(int year, int month);
int weekday_of(const Date &date);               // 0 is Sunday
Date days_after(Date date, int days);

enum class DateOrder : uint8_t { DayMonthYear, MonthDayYear, YearMonthDay };      // 28.12.2026, 12/28/2026, 2026-12-28

namespace dates {

constexpr int LAST_YEAR = 9999;                 // From 1 on
bool is_leap(int year);
bool exists(const Date &date);
std::string text(const Date &date);             // 2026-12-28
// Written like that, or in this order with the same one of . / - and a space between, and a year of four digits
bool parse(const std::string &text, DateOrder order, Date &to);
int days_between(const Date &from, const Date &to);     // Tomorrow is 1, and yesterday -1
Date months_after(const Date &date, int months);        // The last day of a month that is too short for it
int day_of_year(const Date &date);              // From 1

struct Week {
    int year, week;                             // The year that the week counts for, which the date needn't be in
};
// `first_weekday`: 0 is Sunday, 1 Monday. `least`: how many days of the year its first week has at least. As ISO 8601 says it is 4 with
// weeks from Monday. Where they begin with another day it is mostly 1, and so it is here
Week week_of(const Date &date, int first_weekday = 1, int least = 0);

// A date that is set part by part. The day that was wanted comes back: from 31 January over February to March is 31 March
struct Setting {
    Date is{};                                  // Always one that exists
    int wanted = 1;                             // The day
    int first_year = 1, last_year = LAST_YEAR;

    void set(const Date &to);
    void turn(char part, int steps);            // 'd', 'm' or 'y'. Past its end it starts over
    // All that was typed into that part. -1: nothing for it, 0: there may be more, 1: it is full. A year counts once it has four digits
    int type(char part, const std::string &run);
    int most(char part) const { return part == 'd' ? days_in(is.year, is.month) : part == 'm' ? 12 : last_year; }
    int least(char part) const { return part == 'y' ? first_year : 1; }
    int value(char part) const { return part == 'd' ? is.day : part == 'm' ? is.month : is.year; }

private:
    void fit();
};
const char *parts_of(DateOrder order);          // "dmy", "mdy" or "ymd"
char separator_of(DateOrder order);

} // namespace dates

namespace lengths {

struct Parts {
    int days = 0, hours = 0, minutes = 0, seconds = 0;
};
constexpr int MOST_DAYS = 99, MOST_HOURS = 99;  // Hours go up to 23 where there are days
int longest(bool days, bool seconds);           // In seconds
Parts split(int seconds, bool days);
int together(const Parts &parts);
std::string text(int seconds, bool days, bool with_seconds);        // 1:30:00, or 2:01:30:00 with days, or 1:30 without seconds
bool parse(const std::string &text, bool days, bool with_seconds, int &to);
bool of_value(const std::string &text, int &to);                    // 1:30:00 with as many hours as it takes, up to 2399: how one goes from a program to another. text(seconds, false, true) writes it
// What a clock shows: 3:20, 1:03:20, and with tenths 3:20.5. Rounded up it is over only when it is over
std::string shown(int64_t ms, bool tenths, bool up);

} // namespace lengths

} // namespace arx
