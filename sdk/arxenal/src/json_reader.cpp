#include "json_reader.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace arx {

JsonValue JsonValue::object()
{
    JsonValue one;
    one.kind = Kind::Object;
    return one;
}

JsonValue JsonValue::list()
{
    JsonValue one;
    one.kind = Kind::List;
    return one;
}

const JsonValue *JsonValue::find(const std::string &name) const
{
    for (const auto &[key, value] : members) {
        if (key == name) {
            return &value;
        }
    }
    return nullptr;
}

JsonValue *JsonValue::find(const std::string &name)
{
    return const_cast<JsonValue *>(static_cast<const JsonValue *>(this)->find(name));
}

JsonValue &JsonValue::at(const std::string &name)
{
    if (JsonValue *there = find(name)) {
        return *there;
    }
    members.emplace_back(name, JsonValue());
    return members.back().second;
}

JsonValue &JsonValue::add(const std::string &name, JsonValue value)
{
    at(name) = std::move(value);
    return *this;
}

const char *JsonValue::what() const
{
    static const char *const all[] = {"null", "true or false", "a number", "a text", "a list", "an object"};
    return all[static_cast<int>(kind)];
}

// Of what is read, the place is the only state
class JsonReader {
public:
    JsonReader(const std::string &text, size_t deepest) : _text(text), _deepest(deepest) {}

    JsonRead read()
    {
        JsonRead all;
        if (_text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            _at = 3;            // The mark that some editors put at the beginning
        }
        if (value(all.value)) {
            space();
            if (_at < _text.size()) {
                wrong("there is more after its end");
            }
        }
        all.error = _error;
        return all;
    }

private:
    bool wrong(const std::string &what)
    {
        if (_error.empty()) {
            int line = 1;
            for (size_t i = 0; i < _at && i < _text.size(); i++) {
                line += _text[i] == '\n';
            }
            _error = "line " + std::to_string(line) + ": " + what;
        }
        return false;
    }

    void space()
    {
        while (_at < _text.size() && (_text[_at] == ' ' || _text[_at] == '\t' || _text[_at] == '\r' || _text[_at] == '\n')) {
            _at++;
        }
    }

    bool next_is(char letter)
    {
        space();
        if (_at < _text.size() && _text[_at] == letter) {
            _at++;
            return true;
        }
        return false;
    }

    bool word(const char *word, JsonValue &to, JsonValue is)
    {
        const std::string all = word;
        if (_text.compare(_at, all.size(), all) != 0) {
            return wrong("a value was expected. Texts are in quotes");
        }
        _at += all.size();
        to = std::move(is);
        return true;
    }

    // A list of what is open stands in for calls within calls: a task on a chip has little stack, and a file may be anything
    bool value(JsonValue &all)
    {
        std::vector<JsonValue *> open;          // Only the last one in each of them grows, so these stay where they are
        for (JsonValue *to = &all;;) {
            space();
            if (open.size() > _deepest) {
                return wrong("this is nested too deeply");
            }
            if (_at >= _text.size()) {
                return wrong("it ends too early");
            }
            const bool object = _text[_at] == '{';
            if (object || _text[_at] == '[') {
                to->kind = object ? JsonValue::Kind::Object : JsonValue::Kind::List;
                _at++;
                if (!next_is(object ? '}' : ']')) {
                    open.push_back(to);
                    to = next_in(*to);
                    if (!to) {
                        return false;
                    }
                    continue;
                }
            } else if (!one(*to)) {
                return false;
            }
            while (true) {                      // That one is whole. What is after it?
                if (open.empty()) {
                    return true;
                }
                if (next_is(',')) {
                    to = next_in(*open.back());
                    if (!to) {
                        return false;
                    }
                    break;
                }
                const bool in_object = open.back()->is(JsonValue::Kind::Object);
                if (!next_is(in_object ? '}' : ']')) {
                    return wrong(in_object ? "a comma or a } was expected" : "a comma or a ] was expected");
                }
                open.pop_back();
            }
        }
    }

    // Room for another one, with its name if it is in an object. nullptr if there is none
    JsonValue *next_in(JsonValue &in)
    {
        if (in.is(JsonValue::Kind::List)) {
            in.items.emplace_back();
            return &in.items.back();
        }
        space();
        std::string name;
        if (_at >= _text.size() || _text[_at] != '"') {
            wrong(_at < _text.size() && _text[_at] == '}' ? "there is a comma before the }" : "a name in quotes was expected");
            return nullptr;
        }
        if (!quoted(name)) {
            return nullptr;
        }
        if (in.find(name)) {
            wrong("\"" + name + "\" is there twice");
            return nullptr;
        }
        if (!next_is(':')) {
            wrong("a colon was expected after \"" + name + "\"");
            return nullptr;
        }
        in.members.emplace_back(std::move(name), JsonValue());
        return &in.members.back().second;
    }

    // One that has nothing in it
    bool one(JsonValue &to)
    {
        switch (_text[_at]) {
        case '"':
            to.kind = JsonValue::Kind::Text;
            return quoted(to.text);
        case 't': return word("true", to, true);
        case 'f': return word("false", to, false);
        case 'n': return word("null", to, JsonValue());
        case '/': return wrong("JSON has no comments");
        default: return number(to);
        }
    }

    bool digits()
    {
        const size_t from = _at;
        while (_at < _text.size() && _text[_at] >= '0' && _text[_at] <= '9') {
            _at++;
        }
        return _at > from;
    }

    bool number(JsonValue &to)
    {
        const size_t from = _at;
        _at += _text[_at] == '-';
        const size_t first = _at;
        bool fine = digits() && (_text[first] != '0' || _at == first + 1);
        if (fine && _at < _text.size() && _text[_at] == '.') {
            _at++;
            fine = digits();
        }
        if (fine && _at < _text.size() && (_text[_at] == 'e' || _text[_at] == 'E')) {
            _at++;
            _at += _at < _text.size() && (_text[_at] == '-' || _text[_at] == '+');
            fine = digits();
        }
        to.kind = JsonValue::Kind::Number;
        to.number = fine ? strtod(_text.substr(from, _at - from).c_str(), nullptr) : 0;
        return fine && std::isfinite(to.number) ? true : wrong("a value was expected. Texts are in quotes");
    }

    bool code(uint32_t &to)
    {
        to = 0;
        for (int i = 0; i < 4; i++, _at++) {
            const char letter = _at < _text.size() ? _text[_at] : 0;
            const int digit = letter >= '0' && letter <= '9' ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : letter >= 'A' && letter <= 'F' ? letter - 'A' + 10 : -1;
            if (digit < 0) {
                return wrong("\\u needs four hex digits");
            }
            to = to << 4 | static_cast<uint32_t>(digit);
        }
        return true;
    }

    static void add_letter(std::string &to, uint32_t letter)
    {
        const auto byte = [&](uint32_t value) { to += static_cast<char>(value); };
        if (letter < 0x80) {
            byte(letter);
        } else if (letter < 0x800) {
            byte(0xC0 | letter >> 6), byte(0x80 | (letter & 63));
        } else if (letter < 0x10000) {
            byte(0xE0 | letter >> 12), byte(0x80 | (letter >> 6 & 63)), byte(0x80 | (letter & 63));
        } else {
            byte(0xF0 | letter >> 18), byte(0x80 | (letter >> 12 & 63)), byte(0x80 | (letter >> 6 & 63)), byte(0x80 | (letter & 63));
        }
    }

    bool escaped(std::string &to)
    {
        const char letter = _at < _text.size() ? _text[_at++] : 0;
        switch (letter) {
        case '"':
        case '\\':
        case '/': to += letter; return true;
        case 'b': to += '\b'; return true;
        case 'f': to += '\f'; return true;
        case 'n': to += '\n'; return true;
        case 'r': to += '\r'; return true;
        case 't': to += '\t'; return true;
        case 'u': break;
        default: return wrong("a \\ is before a letter that needs none");
        }
        uint32_t first = 0, second = 0;
        if (!code(first)) {
            return false;
        }
        if (first >= 0xD800 && first < 0xDC00) {            // Half of a letter
            if (_text.compare(_at, 2, "\\u") != 0) {
                return wrong("half a letter is missing after \\u");
            }
            _at += 2;
            if (!code(second)) {
                return false;
            }
            if (second < 0xDC00 || second > 0xDFFF) {
                return wrong("half a letter is missing after \\u");
            }
            first = 0x10000 + ((first - 0xD800) << 10) + (second - 0xDC00);
        } else if (first >= 0xDC00 && first <= 0xDFFF) {
            return wrong("half a letter is missing before \\u");
        }
        add_letter(to, first);
        return true;
    }

    bool quoted(std::string &to)
    {
        _at++;
        while (_at < _text.size() && _text[_at] != '"') {
            if (static_cast<unsigned char>(_text[_at]) < 0x20) {
                return wrong("a quote is missing at the end of a text");
            }
            if (_text[_at] == '\\') {
                _at++;
                if (!escaped(to)) {
                    return false;
                }
            } else {
                to += _text[_at++];
            }
        }
        if (_at >= _text.size()) {
            return wrong("a quote is missing at the end of a text");
        }
        _at++;
        return true;
    }

    const std::string &_text;
    const size_t _deepest;
    size_t _at = 0;
    std::string _error;
};

JsonRead read_json(const std::string &text, size_t deepest)
{
    return JsonReader(text, deepest).read();
}

std::string number_text(double number)
{
    char text[32];
    snprintf(text, sizeof(text), "%.7g", number == 0 ? 0 : number);
    return text;
}

static void write_text(std::string &out, const std::string &text)
{
    out += '"';
    for (const char letter : text) {
        if (static_cast<unsigned char>(letter) < 0x20) {
            char code[8];
            snprintf(code, sizeof(code), "\\u%04x", static_cast<unsigned>(letter));
            out += letter == '\n' ? "\\n" : letter == '\t' ? "\\t" : code;
            continue;
        }
        out += letter == '"' || letter == '\\' ? "\\" : "";
        out += letter;
    }
    out += '"';
}

static void write_value(std::string &out, const JsonValue &value, size_t depth)
{
    const auto line = [&](size_t in) { out += '\n' + std::string(2 * in, ' '); };
    switch (value.kind) {
    case JsonValue::Kind::Null: out += "null"; break;
    case JsonValue::Kind::Bool: out += value.on ? "true" : "false"; break;
    case JsonValue::Kind::Number: out += number_text(value.number); break;
    case JsonValue::Kind::Text: write_text(out, value.text); break;
    case JsonValue::Kind::List:
        out += '[';
        for (size_t i = 0; i < value.items.size(); i++) {
            out += i ? "," : "";
            line(depth + 1);
            write_value(out, value.items[i], depth + 1);
        }
        if (!value.items.empty()) {
            line(depth);
        }
        out += ']';
        break;
    case JsonValue::Kind::Object:
        out += '{';
        for (size_t i = 0; i < value.members.size(); i++) {
            out += i ? "," : "";
            line(depth + 1);
            write_text(out, value.members[i].first);
            out += ": ";
            write_value(out, value.members[i].second, depth + 1);
        }
        if (!value.members.empty()) {
            line(depth);
        }
        out += '}';
        break;
    }
}

std::string write_json(const JsonValue &value)
{
    std::string out;
    write_value(out, value, 0);
    return out + '\n';
}

} // namespace arx
