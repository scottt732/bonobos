#pragma once

// Every component of the two catalogs that this renders, what each takes, and what the functions take: a2ui_table.cpp, which test/a2ui_table.py writes out of the catalogue. Constant data, so on a
// chip it stays in flash
#include <cstdint>
#include <string>

namespace arx::a2ui {

enum class Type : uint8_t {
    // Written in the component, or a path, or a call
    String, Number, Whole, Bool, Strings, Color, Picture, Date, Dates,
    // Written, or a path, and no call
    Numbers, Wholes, Rows, Records, Icon, Scale, BasicIcon,
    // Only written
    Enum, Enums, Width, Component, Options, PlainString, PlainNumber, PlainWhole, PlainBool, PlainRecords, Child, Children, Checks, Action,
    // What a function takes
    Any, Bools,
    // Around the components, and in checks and events: a2ui_check.cpp
    Args, Condition, Values, Object, Metadata, Components, Anything,
};
enum : uint8_t { REQUIRED = 1, NULLABLE = 2, HOLES = 4, CAN_BE_NONE = 8 };       // The last: a number, or the empty text, which says that there is none

struct Kind;
struct Property {
    const char *key = nullptr;                  // As A2UI spells it: whyDisabled. nullptr ends a list
    const char *option = nullptr;               // As the kit does: why_disabled. nullptr for what is in it, its checks, and all of the basic catalog
    Type type = Type::Anything;
    uint8_t flags = 0;
    int16_t least = -1;                         // The lowest number, or the shortest list. -1: any
    const char *const *texts = nullptr;         // What an enum can be, or what a callback tells, by the kit's names. To nullptr
    const Property *fields = nullptr;           // Of a record, or of what a function takes
    const Kind *of = nullptr;                   // Whose options these are
    bool is(uint8_t flag) const { return flags & flag; }
};

struct Pair {
    const char *first = nullptr, *second = nullptr;
};
enum class Adds : uint8_t { Nothing, One, Off };        // One more where there is none: not at all, or with nothing else, or with "on": false
struct Write {                                  // What a callback changes: `writes` in renderer.json
    const char *on = nullptr;
    const Pair *puts = nullptr;                 // The option, or the field of a record, and the argument
    const char *into = nullptr;                 // The list that the record is in
    const Pair *where = nullptr;
    Adds adds = Adds::Nothing;
    const char *field_named_by = nullptr, *option_named_by = nullptr, *value = nullptr;
    const char *toggles = nullptr, *toggles_id = nullptr, *toggles_in = nullptr;        // in_or_out
    const char *orders = nullptr, *orders_ids = nullptr;
    bool only_if_said = false;
    const char *without = nullptr;              // As JSON: the records that the component has where the list has none
};

enum : uint8_t { HAS_ID = 1, OVER = 2, FILLS = 4 };
enum class Holds : uint8_t { None, Any, Pages };
struct Kind {
    const char *name = nullptr;                 // As A2UI spells it: IconButton. nullptr ends a list
    const char *component = nullptr;            // As the kit does. nullptr in the basic catalog
    const Property *properties = nullptr;
    const Property *const *groups = nullptr;    // What it shares with others: those of all controls, of all ranges and so on
    const Write *writes = nullptr;
    uint8_t flags = 0;
    Holds inside = Holds::None;
    const char *closes = nullptr;               // The callback after which it isn't there any more
    const char *secret = nullptr;               // The option that nobody may see
    const char *keeps = nullptr, *keeps_while = nullptr;        // The argument that no event tells, and the option that has to be on for that
    const char *nobody_did = nullptr;           // The callback that no person causes
    bool is(uint8_t flag) const { return flags & flag; }
};
struct Function {
    const char *name = nullptr;
    const Property *takes = nullptr;
};

extern const Kind KINDS[], BASIC[];             // Each ends with one without a name
extern const Function FUNCTIONS[];
extern const Pair ICONS[];                      // A2UI's names for icons that the kit has under others
extern const char *const ICONS_WITHOUT_A_PICTURE[];     // And those that it has none for. To nullptr
extern const Kind MESSAGES[];                   // The six that an agent sends, by their names: what the body of each takes

// All that a component takes. `each` gives true to go on
template <class Each> void each_property(const Kind &kind, const Each &each)
{
    for (const Property *one = kind.properties; one && one->key; one++) {
        if (!each(*one)) {
            return;
        }
    }
    for (const Property *const *group = kind.groups; group && *group; group++) {
        for (const Property *one = *group; one->key; one++) {
            if (!each(*one)) {
                return;
            }
        }
    }
}
const Property *property_of(const Kind &kind, const std::string &key);          // nullptr if there is none
const Property *option_of(const Kind &kind, const std::string &option);
const Kind *kind_of(const Kind *all, const std::string &name);                  // By its name in A2UI
const Kind *component_named(const std::string &component);                      // Of the kit's own, by the kit's name
const Function *function_named(const std::string &name);
std::string camel(const std::string &name);                                     // why_disabled becomes whyDisabled

} // namespace arx::a2ui
