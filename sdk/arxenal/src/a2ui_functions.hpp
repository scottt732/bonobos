#pragma once

// The functions of A2UI's basic catalog, and the expressions in `formatString`. What each gives is in catalogue/a2ui/cases/functions.json. In English: there is no system here that knows others
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "a2ui_values.hpp"

namespace arx::a2ui {

struct Arguments {
    std::vector<std::pair<std::string, JsonValue>> all{};
    const JsonValue &operator[](const char *name) const;        // Null if it isn't there
};
// What none of them may go beyond
struct Room {
    int pattern = 256, matched = 1000;
    int64_t work = MOST_ROOM;               // Of all patterns until a surface is made anew. What is left of it
    static constexpr int64_t MOST_ROOM = 2000000;
};
// Works one of them out. False: `why` says why not
bool work_out(const std::string &name, const Arguments &given, Room &room, JsonValue &to, std::string &why);
bool is_email(const std::string &text, Room &room);

struct Expression {
    enum Is : uint8_t { Said, Path, Call } is = Said;
    JsonValue value{};
    std::string name{};                     // The path, or what is called
    std::vector<std::pair<std::string, Expression>> args{};
};
// "Hello ${/name}" in its parts. False if it can't be read
bool read_template(const std::string &text, int deepest, std::vector<Expression> &to);

} // namespace arx::a2ui
