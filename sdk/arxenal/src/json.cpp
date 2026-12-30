#include "../json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace arx {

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

static void state_of(std::string &out, const Affordance &one, bool entered, bool chosen, bool more)
{
    out += '{';
    switch (one.kind) {
    case Kind::Action:
        break;
    case Kind::Reading:
        key(out, "value");
        if (one.unknown) {
            out += "null";
        } else if (!one.text.empty()) {
            quote(out, one.text);
        } else {
            number(out, one.value);
        }
        if (!one.unit.empty()) {
            key(out, "unit");
            quote(out, one.unit);
        }
        break;
    case Kind::Toggle:
        if (!one.unknown) {                 // Left out, as xlinx has it: neither on nor off
            key(out, "on");
            out += one.on ? "true" : "false";
        }
        if (one.standard_on) {
            key(out, "default");
            out += *one.standard_on ? "true" : "false";
        }
        break;
    case Kind::Range:
        key(out, "value");
        if (one.unknown) {
            out += "null";
        } else {
            number(out, one.value);
        }
        key(out, "min");
        number(out, one.min);
        key(out, "max");
        number(out, one.max);
        if (one.steps) {                // A scale: whole steps in place of one that has a size
            key(out, "steps");
            out += std::to_string(one.steps);
            key(out, "at");
            out += one.unknown ? "null" : std::to_string(one.at);
        } else {
            key(out, "step");
            number(out, one.step > 0 ? one.step : 1);
        }
        if (one.standard) {
            key(out, "default");
            number(out, *one.standard);
            if (one.steps) {
                key(out, "default_at");
                out += std::to_string(scales::at_of(one.scale, one.steps, *one.standard));
            }
        }
        if (!one.unit.empty()) {
            key(out, "unit");
            quote(out, one.unit);
        }
        if (one.says) {                         // Also an empty one: don't write a number
            key(out, "says");
            quote(out, *one.says);
        }
        if (one.must_reach) {
            key(out, "takes_hold");
            out += "\"pickup\"";
        }
        if (!one.marks.empty()) {
            key(out, "marks");
            out += '[';
            for (size_t i = 0; i < one.marks.size() && i < 16; i++) {           // As many as a document takes
                const Mark &mark = one.marks[i];
                out += i ? ",{" : "{";
                key(out, "value");
                number(out, mark.value ? *mark.value : scales::value_at(one.scale, one.steps, *mark.at));
                if (mark.at) {
                    key(out, "at");
                    out += std::to_string(*mark.at);
                }
                if (!mark.word.empty()) {
                    key(out, "word");
                    quote(out, mark.word);
                }
                out += '}';
            }
            out += ']';
        }
        break;
    case Kind::List: {
        if (is_choice(one)) {                   // All of them, and which one is set
            const Item *set = nullptr;
            key(out, "options");
            out += '[';
            for (const Item &item : one.items) {
                out += &item == &one.items.front() ? "{" : ",{";
                key(out, "id");
                quote(out, item.id);
                key(out, "label");
                quote(out, item.label.empty() ? item.id : item.label);
                out += '}';
                set = item.chosen ? &item : set;
            }
            out += ']';
            key(out, "selected");
            if (set) {
                quote(out, set->id);
            } else {
                out += "null";
            }
            if (!one.standard_item.empty()) {
                key(out, "default");
                quote(out, one.standard_item);
            }
            break;
        }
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
    if (more) {
        const std::string confirm = name_of(one.confirm) ? name_of(one.confirm) : "";
        const std::pair<const char *, const std::string &> texts[] = {{"why", one.why_disabled}, {"now", one.now}, {"confirm", confirm}, {"read_first", one.read_first}, {"assigned", one.assigned}, {"together", one.together}};
        for (const auto &[name, text] : texts) {
            if (!text.empty()) {
                key(out, name);
                quote(out, text);
            }
        }
        const std::pair<const char *, bool> marks[] = {{"required", one.required}, {"changed", one.changed}, {"held", one.held}, {"learning", one.learning}, {"sprung", one.sprung}};
        for (const auto &[name, is] : marks) {
            if (is) {
                key(out, name);
                out += "true";
            }
        }
        if (one.control) {
            key(out, "control");
            number(out, *one.control);
        }
        if (one.steps) {
            key(out, "scale");
            if (one.scale.kind != ScaleKind::Points) {
                out += one.scale.kind == ScaleKind::Log ? "\"log\"" : "\"even\"";
            } else {
                out += '[';
                for (const ScalePoint &point : one.scale.points) {
                    out += out.back() == '[' ? "{" : ",{";
                    key(out, "at");
                    number(out, static_cast<float>(point.at));
                    key(out, "value");
                    number(out, static_cast<float>(point.value));
                    out += '}';
                }
                out += ']';
            }
        }
        if (one.why_not) {
            key(out, "why_not");
            out += '{';
            key(out, "id");
            quote(out, one.why_not.id);
            key(out, "words");
            quote(out, one.why_not.words);
            out += '}';
        }
    }
    out += '}';
}

std::string to_json(const Registry &registry, const JsonOptions &options)
{
    const std::vector<Affordance> all = registry.list();
    const std::vector<Context> contexts = registry.contexts();
    const std::string entered = registry.entered();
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
    Context top;
    for (const Context &context : contexts) {
        if (context.owner.empty()) {
            top = context;
        }
    }
    key(out, "contexts");
    out += '[';
    for (const Context &context : contexts) {
        out += out.back() == '[' ? "{" : ",{";
        key(out, "id");
        quote(out, context.id);
        key(out, "key");
        quote(out, options.boot.empty() ? registry.key_of(context) : context.id + "#" + options.boot + "." + std::to_string(context.key));
        if (!context.owner.empty()) {
            key(out, "owner");
            quote(out, context.owner);
        }
        if (context.key == top.key) {
            for (const Affordance &one : all) {
                if (one.primary) {
                    key(out, "primary");
                    quote(out, one.id);
                    break;
                }
            }
            key(out, "focused");
            if (entered.empty()) {
                out += "null";
            } else {
                quote(out, entered);
            }
        }
        out += '}';
    }
    out += ']';

    const auto section_of = [&](const std::string &id) {         // Which it is in, and what it is called there
        std::pair<std::string, const std::string *> found{{}, nullptr};
        for (const DocumentGroup &group : options.groups) {
            for (const auto &[one, name] : group.has) {
                found = fitted_id(one) == id ? std::pair(fitted_id(group.id), &name) : found;
            }
        }
        return found;
    };
    bool any = false;
    for (const DocumentGroup &group : options.groups) {
        const std::string id = fitted_id(group.id);
        if (std::none_of(all.begin(), all.end(), [&](const Affordance &one) { return section_of(one.id).first == id; })) {
            continue;
        }
        if (!std::exchange(any, true)) {
            key(out, "groups");
            out += '[';
        }
        out += out.back() == '[' ? "{" : ",{";
        key(out, "id");
        quote(out, id);
        key(out, "label");
        quote(out, group.label.empty() ? id : group.label);
        key(out, "context");
        quote(out, top.id);
        out += '}';
    }
    out += any ? "]" : "";

    std::string choosing;       // The list whose options are wanted now
    for (const Affordance &one : all) {
        if (one.id == entered) {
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
        static const char *const kinds[] = {"action", "toggle", "range", "list", "reading"};
        out += out.back() == '[' ? "{" : ",{";
        key(out, "id");
        quote(out, one.id);
        key(out, "kind");
        quote(out, is_choice(one) ? "choice" : kinds[static_cast<int>(one.kind)]);
        key(out, "context");
        quote(out, top.id);
        const auto [group, name] = section_of(one.id);
        const std::string &label = name && !name->empty() ? *name : one.label;
        if (!label.empty()) {
            key(out, "label");
            quote(out, label);
        }
        if (name) {
            key(out, "group");
            quote(out, group);
        }
        if (one.primary) {
            key(out, "emphasis");
            out += "\"primary\"";
        }
        if (one.passing) {
            key(out, "passing");
            out += "true";
        }
        if (!one.choose_from.empty()) {
            key(out, "choose_from");
            quote(out, one.choose_from);
        }
        key(out, "state");
        state_of(out, one, one.kind != Kind::List || one.id == choosing || !for_choosing(one.id), options.chosen, options.more);
        out += '}';
    }
    out += "]}";
    return out;
}

} // namespace arx
