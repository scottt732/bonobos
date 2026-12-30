#pragma once

#include <string>
#include <utility>
#include <vector>

// Reads and writes JSON as data. For what an app is given as a file, such as a skin. Without exceptions, and it needs only the standard library.
namespace arx {

struct JsonValue {
    enum class Kind : unsigned char { Null, Bool, Number, Text, List, Object };
    Kind kind = Kind::Null;
    bool on = false;
    double number = 0;
    std::string text{};
    std::vector<JsonValue> items{};
    std::vector<std::pair<std::string, JsonValue>> members{};       // In the order in which they were written

    JsonValue() = default;
    JsonValue(const char *is) : kind(Kind::Text), text(is) {}
    JsonValue(std::string is) : kind(Kind::Text), text(std::move(is)) {}
    JsonValue(bool is) : kind(Kind::Bool), on(is) {}
    JsonValue(int is) : kind(Kind::Number), number(is) {}
    JsonValue(double is) : kind(Kind::Number), number(is) {}
    static JsonValue object();
    static JsonValue list();

    bool is(Kind what) const { return kind == what; }
    const JsonValue *find(const std::string &name) const;       // nullptr if there is none, or this isn't an object
    JsonValue *find(const std::string &name);
    JsonValue &at(const std::string &name);                     // Of an object. Made, at the end, if it isn't there
    JsonValue &add(const std::string &name, JsonValue value);   // The same, with a value. Returns this
    const char *what() const;                                   // "a number", for a person
};

struct JsonRead {
    JsonValue value;
    std::string error;          // Empty: it was read. Otherwise what is wrong, and in which line
};
// `deepest`: more in each other is a mistake, or meant to use up the memory. A skin has three, and files of tokens less than twenty
JsonRead read_json(const std::string &text, size_t deepest = 32);
std::string write_json(const JsonValue &value);     // With two spaces for each level, and a line at the end
std::string number_text(double number);             // As it is written: 12, 0.35

} // namespace arx
