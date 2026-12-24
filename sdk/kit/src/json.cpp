#include "../json.hpp"

#include <cmath>
#include <cstdio>

namespace kit {

static void quote(std::string &out, const std::string &text)
{
    out += '"';
    for (const char letter : text) {
        const auto code = static_cast<unsigned char>(letter);
        if (letter == '"' || letter == '\\') {
            out += '\\';
            out += letter;
        } else if (code < 0x20) {
            char hex[8];
            snprintf(hex, sizeof(hex), "\\u%04x", code);
            out += hex;
        } else {
            out += letter;
        }
    }
    out += '"';
}

static void key(std::string &out, const char *name)
{
    if (out.back() != '{' && out.back() != '[') {
        out += ',';
    }
    out += '"';
    out += name;
    out += "\":";
}

static void number(std::string &out, float value)
{
    if (!std::isfinite(value)) {
        out += '0';
        return;
    }
    char text[32];
    snprintf(text, sizeof(text), "%.7g", static_cast<double>(value));
    out += text;
}

static void state_of(std::string &out, const Affordance &one, bool entered, bool chosen)
{
    out += '{';
    switch (one.kind) {
    case Kind::Action:
        break;
    case Kind::Toggle:
        key(out, "on");
        out += one.on ? "true" : "false";
        break;
    case Kind::Range:
        key(out, "value");
        number(out, one.value);
        key(out, "min");
        number(out, one.min);
        key(out, "max");
        number(out, one.max);
        key(out, "step");
        number(out, one.step > 0 ? one.step : 1);
        if (!one.unit.empty()) {
            key(out, "unit");
            quote(out, one.unit);
        }
        break;
    case Kind::List: {
        key(out, "items");
        out += '[';
        const size_t count = entered ? (one.items.size() < 101 ? one.items.size() : 101) : 0;
        for (size_t i = 0; i < count; i++) {
            const Item &item = one.items[i];
            out += i ? ",{" : "{";
            key(out, "id");
            quote(out, item.id);
            key(out, "label");
            quote(out, item.label);
            if (chosen && item.chosen) {
                key(out, "on");
                out += "true";
            }
            out += '}';
        }
        out += ']';
        const int start = entered ? one.items_start : 0;
        key(out, "items_start");
        out += std::to_string(start);
        key(out, "focused_index");
        out += entered && one.focused >= 0 ? std::to_string(one.focused) : "null";
        key(out, "total");
        out += std::to_string(one.total);
        key(out, "more");
        out += start + static_cast<int>(count) < one.total ? "true" : "false";
        break;
    }
    }
    if (one.kind == Kind::Action || !one.enabled) {
        key(out, "enabled");
        out += one.enabled ? "true" : "false";
    }
    out += '}';
}

std::string to_json(const Registry &registry, const JsonOptions &options)
{
    const std::vector<Affordance> all = registry.list();
    const std::vector<Context> contexts = registry.contexts();
    std::string out = "{\"v\":1";
    key(out, "seq");
    out += std::to_string(registry.seq());
    if (!options.title.empty()) {
        key(out, "title");
        quote(out, options.title);
    }
    key(out, "source");
    out += "{\"kind\":\"app\"";
    key(out, "id");
    quote(out, options.app);
    if (options.version > 0) {
        key(out, "version");
        out += std::to_string(options.version);
    }
    out += '}';

    // What is offered belongs to the topmost context that nothing else opened for itself
    std::string top;
    for (const Context &context : contexts) {
        if (context.owner.empty()) {
            top = context.id;
        }
    }
    key(out, "contexts");
    out += '[';
    for (const Context &context : contexts) {
        out += out.back() == '[' ? "{" : ",{";
        key(out, "id");
        quote(out, context.id);
        key(out, "key");
        quote(out, context.id + "#" + (options.boot.empty() ? "" : options.boot + ".") + std::to_string(context.key));
        if (!context.owner.empty()) {
            key(out, "owner");
            quote(out, context.owner);
        }
        if (context.id == top) {
            for (const Affordance &one : all) {
                if (one.primary) {
                    key(out, "primary");
                    quote(out, one.id);
                    break;
                }
            }
            key(out, "focused");
            if (registry.entered().empty()) {
                out += "null";
            } else {
                quote(out, registry.entered());
            }
        }
        out += '}';
    }
    out += ']';

    std::string choosing;       // The list whose options are wanted now
    for (const Affordance &one : all) {
        if (one.id == registry.entered()) {
            choosing = one.choose_from;
        }
    }
    const auto for_choosing = [&](const std::string &id) {
        for (const Affordance &one : all) {
            if (!one.choose_from.empty() && one.choose_from == id) {
                return true;
            }
        }
        return false;
    };
    key(out, "affordances");
    out += '[';
    for (const Affordance &one : all) {
        static const char *const kinds[] = {"action", "toggle", "range", "list"};
        out += out.back() == '[' ? "{" : ",{";
        key(out, "id");
        quote(out, one.id);
        key(out, "kind");
        quote(out, kinds[static_cast<int>(one.kind)]);
        key(out, "context");
        quote(out, top);
        if (!one.label.empty()) {
            key(out, "label");
            quote(out, one.label);
        }
        if (one.primary) {
            key(out, "emphasis");
            out += "\"primary\"";
        }
        if (!one.choose_from.empty()) {
            key(out, "choose_from");
            quote(out, one.choose_from);
        }
        key(out, "state");
        state_of(out, one, one.kind != Kind::List || one.id == choosing || !for_choosing(one.id), options.chosen);
        out += '}';
    }
    out += "]}";
    return out;
}

} // namespace kit
