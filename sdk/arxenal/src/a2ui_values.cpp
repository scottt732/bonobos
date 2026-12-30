#include "a2ui_values.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace arx::a2ui {

using Kind = JsonValue::Kind;

std::string filled(const char *words, const Values &with)
{
    const std::string text = words;
    std::string all;
    for (size_t at = 0; at < text.size();) {
        const size_t end = text[at] == '{' ? text.find('}', at) : std::string::npos;
        const std::string name = end == std::string::npos ? std::string() : text.substr(at + 1, end - at - 1);
        const auto found = std::find_if(with.begin(), with.end(), [&](const auto &one) { return name == one.first; });
        if (found != with.end()) {
            all += found->second;
            at = end + 1;
        } else {
            all += text[at++];
        }
    }
    return all;
}

// --- Texts --------------------------------------------------------------------------------------------------------

Digits digits_of(double number)
{
    char text[40];
    int after = 0;
    if (std::fabs(number) < 1e15 && number == std::floor(number)) {
        snprintf(text, sizeof(text), "%.15e", number);          // A whole one needs no trying
    } else {
        do {
            snprintf(text, sizeof(text), "%.*e", after, number);
        } while (++after < 17 && strtod(text, nullptr) != number);
    }
    Digits all;
    const char *at = text;
    all.negative = *at == '-';
    at += *at == '-';
    for (; *at && *at != 'e'; at++) {
        if (*at >= '0' && *at <= '9') {
            all.digits += *at;
        }
    }
    all.point = (*at ? atoi(at + 1) : 0) + 1;
    all.digits.erase(all.digits.find_last_not_of('0') + 1);
    if (all.digits.empty()) {
        all.point = 1;
    }
    return all;
}

std::string number_as_text(double number)
{
    if (!std::isfinite(number)) {
        return "null";
    }
    const Digits is = digits_of(number);
    if (is.digits.empty()) {
        return "0";
    }
    const int count = static_cast<int>(is.digits.size()), point = is.point;
    std::string text = is.negative ? "-" : "";
    if (point > 21 || point < -5) {
        text += is.digits.substr(0, 1) + (count > 1 ? "." + is.digits.substr(1) : "") + (point > 0 ? "e+" : "e-") + std::to_string(std::abs(point - 1));
    } else if (point <= 0) {
        text += "0." + std::string(static_cast<size_t>(-point), '0') + is.digits;
    } else if (point >= count) {
        text += is.digits + std::string(static_cast<size_t>(point - count), '0');
    } else {
        text += is.digits.substr(0, static_cast<size_t>(point)) + "." + is.digits.substr(static_cast<size_t>(point));
    }
    return text;
}

static void write_quoted(std::string &out, const std::string &text)
{
    out += '"';
    for (const char letter : text) {
        const char *known = letter == '"' ? "\\\"" : letter == '\\' ? "\\\\" : letter == '\n' ? "\\n" : letter == '\t' ? "\\t" : letter == '\r' ? "\\r" : letter == '\b' ? "\\b" : letter == '\f' ? "\\f" : nullptr;
        if (known) {
            out += known;
        } else if (static_cast<unsigned char>(letter) < 0x20) {
            char code[8];
            snprintf(code, sizeof(code), "\\u%04x", static_cast<unsigned>(letter));
            out += code;
        } else {
            out += letter;
        }
    }
    out += '"';
}

static void write_compact(std::string &out, const JsonValue &value)
{
    bool first = true;
    const auto comma = [&] { out += std::exchange(first, false) ? "" : ","; };
    switch (value.kind) {
    case Kind::Null: out += "null"; break;
    case Kind::Bool: out += value.on ? "true" : "false"; break;
    case Kind::Number: out += number_as_text(value.number); break;
    case Kind::Text: write_quoted(out, value.text); break;
    case Kind::List:
        out += '[';
        for (const JsonValue &one : value.items) {
            comma(), write_compact(out, one);
        }
        out += ']';
        break;
    case Kind::Object:
        out += '{';
        for (const auto &[name, one] : value.members) {
            comma(), write_quoted(out, name);
            out += ':';
            write_compact(out, one);
        }
        out += '}';
        break;
    }
}

std::string compact(const JsonValue &value)
{
    std::string out;
    write_compact(out, value);
    return out;
}

std::string as_text(const JsonValue &value)
{
    return value.is(Kind::Null) ? std::string() : value.is(Kind::Text) ? value.text : compact(value);
}

bool is_yes(const JsonValue &value)
{
    switch (value.kind) {
    case Kind::Bool: return value.on;
    case Kind::Number: return value.number != 0;
    case Kind::Text: {
        std::string text = value.text;
        for (char &letter : text) {
            letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + 32) : letter;
        }
        return text == "true";
    }
    case Kind::Object: {
        const JsonValue *valid = value.find("valid");
        return valid && valid->is(Kind::Bool) && valid->on;
    }
    default: return false;
    }
}

std::optional<double> as_number(const JsonValue &value)
{
    if (value.is(Kind::Number)) {
        return value.number;
    }
    if (!value.is(Kind::Text)) {
        return {};
    }
    const char *const spaces = " \t\r\n\v\f";
    const size_t from = value.text.find_first_not_of(spaces);
    if (from == std::string::npos) {
        return {};
    }
    const std::string text = value.text.substr(from, value.text.find_last_not_of(spaces) + 1 - from);
    size_t at = 0;
    const auto digits = [&] {
        const size_t before = at;
        while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
            at++;
        }
        return at - before;
    };
    at += text[at] == '+' || text[at] == '-';
    size_t count = digits();
    if (at < text.size() && text[at] == '.') {
        at++;
        count += digits();
    }
    if (count && at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
        at++;
        at += at < text.size() && (text[at] == '+' || text[at] == '-');
        count = digits();
    }
    const double number = count && at == text.size() ? strtod(text.c_str(), nullptr) : NAN;
    return std::isfinite(number) ? std::optional<double>(number) : std::nullopt;
}

static bool begins_letter(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }

int letters_in(const std::string &text)
{
    return static_cast<int>(std::count_if(text.begin(), text.end(), begins_letter));
}

std::string first_letters(const std::string &text, int count)
{
    for (size_t at = 0; at < text.size(); at++) {
        if (begins_letter(text[at]) && count-- == 0) {
            return text.substr(0, at);
        }
    }
    return text;
}

bool begins_with(const std::string &text, const std::string &with) { return text.compare(0, with.size(), with) == 0; }

bool same(const JsonValue &a, const JsonValue &b)
{
    if (a.kind != b.kind) {
        return false;
    }
    switch (a.kind) {
    case Kind::Null: return true;
    case Kind::Bool: return a.on == b.on;
    case Kind::Number: return a.number == b.number;
    case Kind::Text: return a.text == b.text;
    case Kind::List: return a.items.size() == b.items.size() && std::equal(a.items.begin(), a.items.end(), b.items.begin(), same);
    case Kind::Object:
        for (size_t i = 0; a.members.size() == b.members.size() && i < a.members.size(); i++) {
            const JsonValue *other = b.members[i].first == a.members[i].first ? &b.members[i].second : b.find(a.members[i].first);
            if (!other || !same(a.members[i].second, *other)) {
                return false;
            }
        }
        return a.members.size() == b.members.size();
    }
    return false;
}

static uint64_t hash_bytes(uint64_t hash, const void *bytes, size_t count)      // FNV-1a
{
    for (size_t i = 0; i < count; i++) {
        hash = (hash ^ static_cast<const unsigned char *>(bytes)[i]) * 1099511628211ULL;
    }
    return hash;
}

uint64_t hash_of(const JsonValue &value)
{
    const unsigned char kind = static_cast<unsigned char>(value.kind) + (value.on ? 16 : 0);
    uint64_t hash = hash_bytes(14695981039346656037ULL, &kind, 1);
    if (value.is(Kind::Number)) {
        const double number = value.number == 0 ? 0 : value.number;
        hash = hash_bytes(hash, &number, sizeof(number));
    }
    hash = hash_bytes(hash, value.text.data(), value.text.size());
    for (const JsonValue &one : value.items) {
        const uint64_t inside = hash_of(one);
        hash = hash_bytes(hash, &inside, sizeof(inside));
    }
    uint64_t all = 0;
    for (const auto &[name, one] : value.members) {
        const uint64_t inside = hash_of(one);
        all += hash_bytes(hash_bytes(14695981039346656037ULL, name.data(), name.size()), &inside, sizeof(inside));
    }
    return hash_bytes(hash, &all, sizeof(all));
}

static size_t bytes_beyond(const std::string &text) { return text.capacity() >= sizeof(std::string) ? text.capacity() + 1 : 0; }

size_t bytes_of(const JsonValue &value)
{
    size_t all = sizeof(JsonValue) + bytes_beyond(value.text);
    for (const JsonValue &one : value.items) {
        all += bytes_of(one);
    }
    for (const auto &[name, one] : value.members) {
        all += sizeof(std::string) + bytes_beyond(name) + bytes_of(one);
    }
    return all;
}

bool erase(JsonValue &object, const std::string &name)
{
    const auto found = std::find_if(object.members.begin(), object.members.end(), [&](const auto &one) { return one.first == name; });
    if (found == object.members.end()) {
        return false;
    }
    object.members.erase(found);
    return true;
}

Outline outline_of(const std::string &json)
{
    Outline all;
    size_t depth = 0, at = 0;
    bool value = true, named = false;       // A value may begin here. The name before it was surfaceId, in the body of the message
    const auto one = [&] {
        if (value) {
            all.values++;
            all.depth = std::max(all.depth, depth);
        }
        value = false;
    };
    while (at < json.size()) {
        const char letter = json[at];
        if (letter == '"') {
            const size_t from = ++at;
            while (at < json.size() && json[at] != '"') {
                at += json[at] == '\\' ? 2 : 1;
            }
            const size_t end = std::min(at++, json.size());
            size_t next = at;
            while (next < json.size() && (json[next] == ' ' || json[next] == '\n' || json[next] == '\t' || json[next] == '\r')) {
                next++;
            }
            if (next < json.size() && json[next] == ':') {      // A name
                named = depth == 2 && json.compare(from, end - from, "surfaceId") == 0;
                at = next + 1;
                value = true;
                continue;
            }
            if (std::exchange(named, false) && all.surface.empty() && end - from <= 1000) {
                const JsonRead text = read_json("\"" + json.substr(from, end - from) + "\"");
                all.surface = text.error.empty() ? text.value.text : std::string();
            }
            one();
            continue;
        }
        if (letter == '{' || letter == '[') {
            one();
            depth++;
            value = letter == '[';
            named = false;
        } else if (letter == '}' || letter == ']') {
            depth -= depth > 0;
            value = false;
        } else if (letter == ',') {
            value = true, named = false;
        } else if (letter != ' ' && letter != '\n' && letter != '\t' && letter != '\r' && letter != ':') {
            one();                          // A number or a word: its other letters aren't one more
        }
        at++;
    }
    return all;
}

void measure(const JsonValue &value, size_t depth, Outline &to)
{
    to.values++;
    to.depth = std::max(to.depth, depth);
    for (const JsonValue &one : value.items) {
        measure(one, depth + 1, to);
    }
    for (const auto &one : value.members) {
        measure(one.second, depth + 1, to);
    }
}

// --- Places -------------------------------------------------------------------------------------------------------

bool way_to(const std::string &path, const std::string &scope, Way &to)
{
    const std::string whole = !path.empty() && path[0] == '/' ? path : path.empty() || path == "." ? scope : scope + "/" + path;
    to.clear();
    std::string name;
    const auto end = [&] {
        if (!name.empty()) {
            to.push_back(std::exchange(name, {}));
        }
    };
    for (size_t i = 0; i < whole.size(); i++) {
        if (whole[i] == '/') {
            end();
        } else if (whole[i] == '~') {
            i++;
            if (i >= whole.size() || (whole[i] != '0' && whole[i] != '1')) {
                return false;
            }
            name += whole[i] == '0' ? '~' : '/';
        } else {
            name += whole[i];
        }
    }
    end();
    // Names that a program in JavaScript would trip over. No platform takes them, so that all are the same
    return std::none_of(to.begin(), to.end(), [](const std::string &one) { return one == "__proto__" || one == "constructor" || one == "prototype"; });
}

std::string escaped(const std::string &name)
{
    std::string all;
    for (const char letter : name) {
        all += letter == '~' ? "~0" : letter == '/' ? "~1" : std::string(1, letter);
    }
    return all;
}

std::string path_of(const Way &way)
{
    std::string path;
    for (const std::string &one : way) {
        path += "/" + escaped(one);
    }
    return path;
}

// In a list a place is a number, without zeros before it. -1 for what is none
static int place_in(const std::string &name)
{
    if (name.empty() || name.size() > 9 || (name[0] == '0' && name.size() > 1) || name.find_first_not_of("0123456789") != std::string::npos) {
        return -1;
    }
    return atoi(name.c_str());
}

const JsonValue *look_up(const JsonValue &data, const Way &way, size_t from)
{
    const JsonValue *now = &data;
    for (size_t i = from; now && i < way.size(); i++) {
        if (now->is(Kind::List)) {
            const int at = place_in(way[i]);
            now = at >= 0 && at < static_cast<int>(now->items.size()) ? &now->items[static_cast<size_t>(at)] : nullptr;
        } else {
            now = now->find(way[i]);
        }
    }
    return now;
}

// Goes along the way. `each` gets what is there, or nullptr, and which place in a list is meant
template <class Each> static bool along(const JsonValue &data, const Way &way, const Each &each)
{
    const JsonValue *now = &data;
    for (const std::string &name : way) {
        const int at = place_in(name);
        const bool nothing = !now || now->is(Kind::Null), in_list = nothing ? at >= 0 : now->is(Kind::List);
        if (!each(now, in_list, at)) {
            return false;
        }
        now = nothing ? nullptr : in_list ? at < static_cast<int>(now->items.size()) ? &now->items[static_cast<size_t>(at)] : nullptr : now->find(name);
    }
    return true;
}

bool can_put(const JsonValue &data, const Way &way, int highest)
{
    return along(data, way, [&](const JsonValue *now, bool in_list, int at) { return in_list ? at >= 0 && at <= highest : !now || now->is(Kind::Null) || now->is(Kind::Object); });
}

size_t made_by(const JsonValue &data, const Way &way)
{
    size_t count = 0;
    along(data, way, [&](const JsonValue *now, bool in_list, int at) {
        const size_t there = now ? now->items.size() : 0;
        count += !now;
        count += in_list && static_cast<size_t>(at) > there ? static_cast<size_t>(at) - there : 0;
        return true;
    });
    return count;
}

void put(JsonValue &data, const Way &way, JsonValue value)
{
    if (way.empty()) {
        data = value.is(Kind::Null) ? JsonValue::object() : std::move(value);
        return;
    }
    const bool away = value.is(Kind::Null);
    JsonValue *to = &data;
    for (size_t i = 0; i < way.size(); i++) {
        const int at = place_in(way[i]);
        if (to->is(Kind::Null)) {
            if (away) {
                return;                     // There is nothing to take away
            }
            *to = at >= 0 ? JsonValue::list() : JsonValue::object();
        }
        if (to->is(Kind::List)) {
            if (at < 0 || at >= static_cast<int>(to->items.size())) {
                if (away || at < 0) {           // No place in a list has a name. What was an object when a secret was bound to it can be a list by now
                    return;
                }
                to->items.resize(static_cast<size_t>(at) + 1);
            }
            to = &to->items[static_cast<size_t>(at)];
        } else {
            if (away && !to->find(way[i])) {
                return;
            }
            if (away && i + 1 == way.size()) {
                erase(*to, way[i]);
                return;
            }
            to = &to->at(way[i]);
        }
    }
    *to = std::move(value);
}

bool is_in(const std::string &place, const std::string &other)
{
    return begins_with(place, other) && (place.size() == other.size() || place[other.size()] == '/');
}

} // namespace arx::a2ui
