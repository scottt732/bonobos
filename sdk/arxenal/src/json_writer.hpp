#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace arx {

// Just enough to write JSON. Its lines come from who writes it into a file
struct Json {
    std::string out;
    void comma()
    {
        if (!out.empty() && out.back() != '{' && out.back() != '[' && out.back() != ':') {
            out += ',';
        }
    }
    void key(const char *name)
    {
        comma();
        out += quoted(name) + ":";
    }
    static std::string quoted(const std::string &text)
    {
        std::string all = "\"";
        for (const char letter : text) {
            if (letter == '\n' || letter == '\t') {
                all += letter == '\n' ? "\\n" : "\\t";
                continue;
            }
            all += letter == '"' || letter == '\\' ? "\\" : "";
            all += letter;
        }
        return all + "\"";
    }
    void value(const char *text) { out += quoted(text); }
    void value(const std::string &text) { out += quoted(text); }
    void value(bool on) { out += on ? "true" : "false"; }
    void value(int number) { out += std::to_string(number); }
    void value(int64_t number) { out += std::to_string(number); }
    void value(double number)
    {
        if (!std::isfinite(number)) {           // JSON has no word for it but this, and the kit means the same by both: nobody knows
            out += "null";
            return;
        }
        char text[32];
        snprintf(text, sizeof(text), "%.7g", number);
        out += text;
    }
    void value(float number) { value(static_cast<double>(number)); }
    template <class T> void value(const std::vector<T> &all)
    {
        out += '[';
        for (const T &one : all) {
            comma();
            value(one);
        }
        out += ']';
    }
    // An object or an array, in one or as the value of a key
    void open(char what)
    {
        comma();
        out += what;
    }
    void close(char what) { out += what; }
    template <class T> void add(const char *name, const T &what)
    {
        key(name);
        value(what);
    }
    void add_raw(const char *name, const std::string &json)
    {
        key(name);
        out += json;
    }
    void raw(const std::string &json)
    {
        comma();
        out += json;
    }
};

} // namespace arx
