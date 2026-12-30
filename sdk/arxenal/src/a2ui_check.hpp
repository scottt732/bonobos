#pragma once

// Whether what an agent sends is what A2UI's schemas and the two catalogs say, before anything is done with it
#include <string>
#include <vector>
#include "a2ui_table.hpp"
#include "a2ui_values.hpp"

namespace arx::a2ui {

enum class Catalog : uint8_t { None, Unknown, Ours, Basic };            // None: nobody said one
Catalog catalog_named(const std::string *id);
const char *id_of(Catalog catalog);

struct Problem {
    const char *code;
    std::string path, message;
};

bool is_id(const JsonValue &value);
bool is_color(const std::string &text);
bool is_icon(const std::string &name);
bool is_scale(const JsonValue &value);                                  // "even", "log" or points that rise

// Looks through a message, and remembers what is wrong. `catalog`: that of the surface, for calls that don't say theirs
class Checker {
public:
    explicit Checker(const std::string *catalog = nullptr) : _catalog(catalog) {}
    std::vector<Problem> problems{};

    void add(const std::string &path, std::string message, const char *code = "VALIDATION_FAILED") { problems.push_back({code, path.empty() ? "/" : path, std::move(message)}); }
    void bad(const std::string &path, const char *what, const Values &with = {});
    // It has only what is named, and all that has to be there. `more`: a second list
    bool object(const JsonValue &value, const std::string &path, const Property *takes, const Kind *more = nullptr);
    void value(const JsonValue &value, const Property &property, const std::string &path);

private:
    bool dynamic(const JsonValue &value, const std::string &path, bool calls = true);
    void call(const JsonValue &value, const std::string &path);
    void action(const JsonValue &value, const std::string &path);
    void deep(const JsonValue &value, const std::string &path);
    void names(const JsonValue &value, const std::string &path);
    template <class Each> void list(const JsonValue &value, const std::string &path, int least, const Each &each);
    const std::string *_catalog;
};

extern const Property ENVELOPE[], ACTION[];
const Property *body_of(const std::string &kind);                       // What a message of that kind has in it. nullptr: there is none

} // namespace arx::a2ui
