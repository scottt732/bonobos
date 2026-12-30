#include "a2ui_check.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "a2ui_words.hpp"
#include "names.hpp"

namespace arx::a2ui {

using Is = JsonValue::Kind;

// --- The tables ---------------------------------------------------------------------------------------------------

const Property *property_of(const Kind &kind, const std::string &key)
{
    const Property *found = nullptr;
    each_property(kind, [&](const Property &one) { return found = key == one.key ? &one : nullptr, !found; });
    return found;
}

const Property *option_of(const Kind &kind, const std::string &option)
{
    const Property *found = nullptr;
    each_property(kind, [&](const Property &one) { return found = one.option && option == one.option ? &one : nullptr, !found; });
    return found;
}

const Kind *kind_of(const Kind *all, const std::string &name)
{
    for (; all->name; all++) {
        if (name == all->name) {
            return all;
        }
    }
    return nullptr;
}

const Kind *component_named(const std::string &component)
{
    for (const Kind *one = KINDS; one->name; one++) {
        if (component == one->component) {
            return one;
        }
    }
    return nullptr;
}

const Function *function_named(const std::string &name)
{
    for (const Function *one = FUNCTIONS; one->name; one++) {
        if (name == one->name) {
            return one;
        }
    }
    return nullptr;
}

std::string camel(const std::string &name)
{
    std::string all;
    for (size_t i = 0; i < name.size(); i++) {
        if (name[i] == '_' && i + 1 < name.size()) {
            i++;
            all += name[i] >= 'a' && name[i] <= 'z' ? static_cast<char>(name[i] - 32) : name[i];
        } else {
            all += name[i];
        }
    }
    return all;
}

Catalog catalog_named(const std::string *id)
{
    return !id ? Catalog::None : *id == catalog::ARXENAL ? Catalog::Ours : *id == catalog::BASIC ? Catalog::Basic : Catalog::Unknown;
}
const char *id_of(Catalog catalog) { return catalog == Catalog::Basic ? catalog::BASIC : catalog::ARXENAL; }

// --- What isn't in the catalogs -----------------------------------------------------------------------------------

static const char *const LIVE[] = {"off", "polite", "assertive", nullptr};
static constexpr Property ACCESSIBILITY[] = {{"label", nullptr, Type::String}, {"description", nullptr, Type::String}, {"live", nullptr, Type::Enum, 0, -1, LIVE}, {"hidden", nullptr, Type::Bool}, {}};
const Property ENVELOPE[] = {{"id"}, {"component", nullptr, Type::PlainString, REQUIRED}, {"@catalogId", nullptr, Type::PlainString}, {"@accessibility", nullptr, Type::Args, 0, -1, nullptr, ACCESSIBILITY}, {"@metadata", nullptr, Type::Metadata}, {}};
const Property ACTION[] = {{"", nullptr, Type::Action}, {}};

const Property *body_of(const std::string &kind)
{
    const Kind *one = kind_of(MESSAGES, kind);
    return one ? one->properties : nullptr;
}

static bool is_basic_icon(const std::string &name)
{
    const Pair *known = ICONS;
    while (known->first && name != known->first) {
        known++;
    }
    const char *const *other = ICONS_WITHOUT_A_PICTURE;
    while (*other && name != *other) {
        other++;
    }
    return known->first || *other;
}

// Letters of other alphabets count as such, without looking up which of them may begin a name: that would take a table of some 10 KB
bool is_id(const JsonValue &value)
{
    if (!value.is(Is::Text) || value.text.empty()) {
        return false;
    }
    for (size_t i = 0; i < value.text.size(); i++) {
        const char one = value.text[i];
        if (!(one == '_' || (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || static_cast<unsigned char>(one) >= 0x80 || (i > 0 && one >= '0' && one <= '9'))) {
            return false;
        }
    }
    return true;
}

bool is_color(const std::string &text)
{
    return (text.size() == 7 || text.size() == 9) && text[0] == '#' && text.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos;
}

bool is_icon(const std::string &name) { return icon_named(name); }

bool is_scale(const JsonValue &value)
{
    if (value.is(Is::Text)) {
        return value.text == "even" || value.text == "log";
    }
    if (!value.is(Is::List) || value.items.size() < 2) {
        return false;
    }
    double at = -1, now = 0;
    for (const JsonValue &one : value.items) {
        const JsonValue *place = one.find("at"), *number = one.find("value");
        const bool first = &one == &value.items.front(), last = &one == &value.items.back();
        if (!place || !number || !place->is(Is::Number) || !number->is(Is::Number) || (first && place->number != 0) || (last && place->number != 1) || (!first && (place->number <= at || number->number <= now))) {
            return false;
        }
        at = place->number, now = number->number;
    }
    return true;
}

// --- Checker ------------------------------------------------------------------------------------------------------

void Checker::bad(const std::string &path, const char *what, const Values &with) { add(path, filled(wrong::WRONG, {{"what", filled(what, with)}})); }

static bool is_whole(const JsonValue &value) { return value.is(Is::Number) && value.number == std::floor(value.number); }

bool Checker::object(const JsonValue &value, const std::string &path, const Property *takes, const Kind *more)
{
    if (!value.is(Is::Object)) {
        bad(path, what::OBJECT);
        return false;
    }
    const size_t before = problems.size();
    for (const auto &[key, one] : value.members) {
        const Property *property = takes;
        while (property && property->key && key != property->key) {
            property++;
        }
        property = property && property->key ? property : more ? property_of(*more, key) : nullptr;
        const std::string at = path + "/" + escaped(key);
        if (property) {
            this->value(one, *property, at);
        } else if (key[0] == '@') {
            add(at, filled(wrong::RESERVED, {{"name", key}}), "INVALID_RESERVED_KEY");
        } else {
            add(at, filled(wrong::UNKNOWN_PROPERTY, {{"name", key}}));
        }
    }
    const auto missing = [&](const Property &one) {
        if (one.is(REQUIRED) && !value.find(one.key)) {
            add(path + "/" + escaped(one.key), filled(wrong::MISSING, {{"name", one.key}}));
        }
        return true;
    };
    for (const Property *one = takes; one && one->key; one++) {
        missing(*one);
    }
    if (more) {
        each_property(*more, missing);
    }
    return problems.size() == before;
}

// A path or a call. False if it is neither
bool Checker::dynamic(const JsonValue &value, const std::string &path, bool calls)
{
    static const Property PATH[] = {{"@path", nullptr, Type::PlainString, REQUIRED}, {}};
    if (value.find("@path")) {
        object(value, path, PATH);
        return true;
    }
    if (calls && value.find("@call")) {
        call(value, path);
        return true;
    }
    return false;
}

void Checker::call(const JsonValue &value, const std::string &path)
{
    static constexpr Property OFFSET[] = {{"offset", nullptr, Type::Number}, {}};
    static const Property INDEX[] = {{"@call", nullptr, Type::PlainString, REQUIRED}, {"args", nullptr, Type::Args, 0, -1, nullptr, OFFSET}, {}};
    const JsonValue *name = value.find("@call"), *own = value.find("catalogId");
    if (!name || !name->is(Is::Text)) {
        bad(path + "/@call", what::STRING);
        return;
    }
    if (name->text == "@index") {
        object(value, path, INDEX);
        return;
    }
    const std::string other = own && !own->is(Is::Null) && !own->is(Is::Text) ? as_text(*own) : std::string();
    const std::string *from = !own || own->is(Is::Null) ? _catalog : own->is(Is::Text) ? &own->text : &other;
    const Catalog catalog = catalog_named(from);
    if (catalog == Catalog::None || catalog == Catalog::Unknown) {
        add(path + (own ? "/catalogId" : "/@call"), from ? filled(wrong::NO_CATALOG, {{"name", *from}}) : wrong::NO_DEFAULT_CATALOG, "CATALOG_NOT_FOUND");
        return;
    }
    const Function *function = catalog == Catalog::Basic ? function_named(name->text) : nullptr;
    if (!function) {
        add(path + "/@call", filled(wrong::NO_FUNCTION, {{"name", name->text}}));
        return;
    }
    const Property all[] = {{"@call", nullptr, Type::PlainString, REQUIRED}, {"catalogId", nullptr, Type::PlainString}, {"args", nullptr, Type::Args, REQUIRED, -1, nullptr, function->takes}, {}};
    object(value, path, all);
}

template <class Each> void Checker::list(const JsonValue &value, const std::string &path, int least, const Each &each)
{
    if (!value.is(Is::List) || static_cast<int>(value.items.size()) < least) {
        bad(path, least > 0 ? what::LIST_FROM : what::LIST, {{"n", std::to_string(least)}});
        return;
    }
    for (size_t i = 0; i < value.items.size(); i++) {
        each(value.items[i], path + "/" + std::to_string(i));
    }
}

static bool all_texts(const JsonValue &value)
{
    return value.is(Is::List) && std::all_of(value.items.begin(), value.items.end(), [](const JsonValue &one) { return one.is(Is::Text); });
}

static std::string joined(const char *const *all)
{
    std::string text;
    for (; all && *all; all++) {
        text += (text.empty() ? "" : ", ") + std::string(*all);
    }
    return text;
}

static bool is_one_of(const JsonValue &value, const char *const *all)
{
    for (; value.is(Is::Text) && all && *all; all++) {
        if (value.text == *all) {
            return true;
        }
    }
    return false;
}

void Checker::value(const JsonValue &value, const Property &property, const std::string &path)
{
    static const Property BOOL = {"", nullptr, Type::Bool};
    static const Property SVG[] = {{"svgPath", nullptr, Type::String, REQUIRED}, {}}, CHECK[] = {{"condition", nullptr, Type::Condition, REQUIRED}, {"message", nullptr, Type::PlainString}, {}};
    static const Property CHILDREN[] = {{"componentId", nullptr, Type::Child, REQUIRED}, {"path", nullptr, Type::PlainString, REQUIRED}, {}}, EXTENSIONS[] = {{"extensions", nullptr, Type::Object}, {}};
    switch (property.type) {
    case Type::String:
    case Type::Picture:
    case Type::Date:
        if (!value.is(Is::Text) && !dynamic(value, path)) {
            bad(path, what::STRING);
        }
        break;
    case Type::Color:
        if (value.is(Is::Text) ? !is_color(value.text) : !dynamic(value, path)) {
            bad(path, what::COLOR);
        }
        break;
    case Type::Number:
    case Type::Whole:
        if (!value.is(Is::Number) && !(property.is(CAN_BE_NONE) && value.is(Is::Text) && value.text.empty()) && !dynamic(value, path)) {
            bad(path, what::NUMBER);
        }
        break;
    case Type::Bool:
        if (!value.is(Is::Bool) && !dynamic(value, path)) {
            bad(path, what::BOOL);
        }
        break;
    case Type::Strings:
    case Type::Dates:
        if (!all_texts(value) && !dynamic(value, path)) {
            bad(path, what::STRINGS);
        }
        break;
    case Type::Bools: list(value, path, LV_MAX(0, property.least), [&](const JsonValue &one, const std::string &at) { this->value(one, BOOL, at); }); break;
    case Type::Numbers:
    case Type::Wholes:
        if (!dynamic(value, path, false)) {
            const bool whole = property.type == Type::Wholes;
            list(value, path, 0, [&](const JsonValue &one, const std::string &at) {
                if (whole ? !is_whole(one) : !one.is(Is::Number) && !(one.is(Is::Null) && property.is(HOLES))) {
                    bad(at, whole ? what::WHOLE : what::NUMBER);
                }
            });
        }
        break;
    case Type::Rows:
        if (!dynamic(value, path, false)) {
            list(value, path, 0, [&](const JsonValue &one, const std::string &at) { all_texts(one) ? void() : bad(at, what::STRINGS); });
        }
        break;
    case Type::Records:
        if (!dynamic(value, path, false)) {
            list(value, path, 0, [&](const JsonValue &one, const std::string &at) { object(one, at, property.fields); });
        }
        break;
    case Type::PlainRecords: list(value, path, LV_MAX(0, property.least), [&](const JsonValue &one, const std::string &at) { object(one, at, property.fields); }); break;
    case Type::Options: object(value, path, nullptr, property.of); break;
    case Type::Args: object(value, path, property.fields); break;
    case Type::Enum:
        if (!is_one_of(value, property.texts)) {
            bad(path, what::ONE_OF, {{"all", joined(property.texts)}});
        }
        break;
    case Type::Enums:
        list(value, path, 0, [&](const JsonValue &one, const std::string &at) { is_one_of(one, property.texts) ? void() : bad(at, what::ONE_OF, {{"all", joined(property.texts)}}); });
        break;
    case Type::Width:
        if (!(is_whole(value) && value.number >= 1) && !(value.is(Is::Text) && (value.text == "natural" || value.text == "fill"))) {
            bad(path, what::WIDTH);
        }
        break;
    case Type::Icon:
        if (!(value.is(Is::Text) && icon_named(value.text)) && !dynamic(value, path, false)) {
            bad(path, what::ICON);
        }
        break;
    case Type::BasicIcon:
        if (value.find("svgPath")) {
            object(value, path, SVG);
        } else if (!(value.is(Is::Text) && is_basic_icon(value.text)) && !dynamic(value, path, false)) {
            bad(path, what::ICON);
        }
        break;
    case Type::Scale:
        if (!is_scale(value) && !dynamic(value, path, false)) {
            bad(path, what::SCALE);
        }
        break;
    case Type::Component:
    case Type::Child:
        if (!is_id(value)) {
            bad(path, what::ID);
        }
        break;
    case Type::Children:
        if (value.is(Is::Object)) {
            object(value, path, CHILDREN);
        } else if (!value.is(Is::List) || !std::all_of(value.items.begin(), value.items.end(), is_id)) {
            bad(path, what::CHILDREN);
        }
        break;
    case Type::Action: action(value, path); break;
    case Type::Checks: list(value, path, 0, [&](const JsonValue &one, const std::string &at) { object(one, at, CHECK); }); break;
    case Type::Condition:
        if (!dynamic(value, path)) {
            bad(path, what::CONDITION);
        }
        break;
    case Type::Any:
        if (value.is(Is::Object) && !dynamic(value, path)) {
            names(value, path);
        }
        break;
    case Type::Values:
        if (value.is(Is::Object)) {
            for (const auto &[key, one] : value.members) {
                deep(one, path + "/" + escaped(key));
            }
        } else {
            bad(path, what::OBJECT);
        }
        break;
    case Type::PlainString: value.is(Is::Text) ? void() : bad(path, what::STRING); break;
    case Type::PlainBool: value.is(Is::Bool) ? void() : bad(path, what::BOOL); break;
    case Type::PlainNumber: value.is(Is::Number) ? void() : bad(path, what::NUMBER); break;
    case Type::PlainWhole:
        if (!is_whole(value) || (property.least >= 0 && value.number < property.least)) {
            bad(path, property.least < 0 ? what::WHOLE : what::WHOLE_FROM, {{"n", std::to_string(property.least)}});
        }
        break;
    case Type::Object: value.is(Is::Object) ? void() : bad(path, what::OBJECT); break;
    case Type::Metadata: object(value, path, EXTENSIONS); break;
    case Type::Components: list(value, path, 1, [](const JsonValue &, const std::string &) {}); break;      // Each is looked at by itself, as the others are taken without it
    case Type::Anything: break;
    }
}

// Names that begin with one @ mean something, and two stand for one
void Checker::names(const JsonValue &value, const std::string &path)
{
    for (const auto &one : value.members) {
        if (one.first[0] == '@' && one.first[1] != '@') {
            add(path + "/" + escaped(one.first), filled(wrong::RESERVED, {{"name", one.first}}), "INVALID_RESERVED_KEY");
        }
    }
}

void Checker::deep(const JsonValue &value, const std::string &path)
{
    if (value.is(Is::Object) && dynamic(value, path)) {
        return;
    }
    names(value, path);
    for (size_t i = 0; i < value.items.size(); i++) {
        deep(value.items[i], path + "/" + std::to_string(i));
    }
    for (const auto &[key, one] : value.members) {
        deep(one, path + "/" + escaped(key));
    }
}

void Checker::action(const JsonValue &value, const std::string &path)
{
    static const Property EVENT[] = {{"name", nullptr, Type::PlainString, REQUIRED}, {"userMessage", nullptr, Type::String}, {"context", nullptr, Type::Values}, {}};
    const std::string only = value.members.size() == 1 ? value.members[0].first : std::string();
    if (only == "event") {
        object(value.members[0].second, path + "/event", EVENT);
    } else if (only != "functionCall") {
        bad(path, what::ACTION);
    } else if (const JsonValue &one = value.members[0].second; !one.is(Is::Object)) {
        bad(path + "/functionCall", what::OBJECT);
    } else {
        call(one, path + "/functionCall");
    }
}

} // namespace arx::a2ui
