#pragma once

// JSON as A2UI takes it: what a value is as a text, a number or a yes, and the places in the data of a surface
#include <cstdint>             // GCC for a chip has it from nowhere else
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "json_reader.hpp"

namespace arx::a2ui {

using Values = std::vector<std::pair<const char *, std::string>>;
std::string filled(const char *words, const Values &with);              // "There is no {name} here."

// --- Texts --------------------------------------------------------------------------------------------------------

// Its shortest digits that read as the same number: 21.5 is "215", with the point after 2 of them. As JavaScript, every platform writes by these
struct Digits {
    bool negative = false;
    std::string digits{};
    int point = 0;
};
Digits digits_of(double number);
std::string number_as_text(double number);                              // 21.5, 1e+21
std::string compact(const JsonValue &value);                            // JSON without a space in it
std::string as_text(const JsonValue &value);
bool is_yes(const JsonValue &value);
std::optional<double> as_number(const JsonValue &value);                // A text that is written as one is one
int letters_in(const std::string &text);
std::string first_letters(const std::string &text, int count);
bool begins_with(const std::string &text, const std::string &with);

bool same(const JsonValue &a, const JsonValue &b);                      // The order of an object's keys doesn't count
uint64_t hash_of(const JsonValue &value);                               // The same for the same, in any order of keys
size_t bytes_of(const JsonValue &value);                                // About how much memory it takes
bool erase(JsonValue &object, const std::string &name);

// Before a message is read: how deep it is, how many values are in it, and which surface it is about. It takes no memory by what is in there
struct Outline {
    size_t depth = 0, values = 0;       // The message itself is at 0, and one value
    std::string surface{};
};
Outline outline_of(const std::string &json);
void measure(const JsonValue &value, size_t depth, Outline &to);

// --- Places -------------------------------------------------------------------------------------------------------

using Way = std::vector<std::string>;                                   // The names on the way to a place
bool way_to(const std::string &path, const std::string &scope, Way &to);        // False for what is no place. `scope`: where what is relative begins
std::string path_of(const Way &way);                                    // "" for all of it
std::string escaped(const std::string &name);
const JsonValue *look_up(const JsonValue &data, const Way &way, size_t from = 0);
// Whether something can be there: not in a text or a number, and in a list at most so far down
bool can_put(const JsonValue &data, const Way &way, int highest);
size_t made_by(const JsonValue &data, const Way &way);                  // How many values there would be more, besides the one that is put there: what is on the way to it, and what is before it in a list
void put(JsonValue &data, const Way &way, JsonValue value);             // Null takes it away, and in a list leaves null. Only after can_put()
bool is_in(const std::string &place, const std::string &other);         // It is that, or in it

} // namespace arx::a2ui
