// What stands for a component of A2UI's basic catalog: catalogue/a2ui/basic.json, and README.md there, "The basic catalog" (156)
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include "a2ui_engine.hpp"
#include "a2ui_words.hpp"

namespace arx::a2ui {

using Is = JsonValue::Kind;

// --- A text without the marks of Markdown -------------------------------------------------------------------------

static bool is_in_word(const std::string &line, size_t at)
{
    const char one = at < line.size() ? line[at] : ' ';
    return (one >= '0' && one <= '9') || (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || static_cast<unsigned char>(one) >= 0x80;
}

// From left to right. Each mark ends at the next one like it or is no mark, so it takes no longer for a text that means to make it long
static std::string plain_line(const std::string &line, int depth = 0)
{
    static const char *const MARKS[] = {"**", "__", "*", "_", "`"};
    std::string made;
    bool none[5] = {}, no_links = false;        // Marks that don't come again
    for (size_t at = 0; at < line.size();) {
        const size_t link = line[at] == '[' ? 1 : line.compare(at, 2, "![") == 0 ? 2 : 0;
        if (link && !no_links) {
            const size_t middle = line.find("](", at), next = line.find(']', at), end = middle == std::string::npos ? middle : line.find(')', middle);
            if (end == std::string::npos) {
                no_links = true;
            } else if (middle == next) {
                made += line.substr(at + link, middle - at - link);
                at = end + 1;
                continue;
            }
        }
        size_t mark = 0;
        while (mark < 5 && line.compare(at, std::char_traits<char>::length(MARKS[mark]), MARKS[mark]) != 0) {
            mark++;
        }
        const size_t length = mark < 5 ? std::char_traits<char>::length(MARKS[mark]) : 1;
        if (mark < 5 && !none[mark]) {
            const size_t from = at + length, end = line.find(MARKS[mark], from);
            if (end == std::string::npos) {
                none[mark] = true;
            } else if (end > from && line[from] != ' ' && line[end - 1] != ' ' && !(line[at] == '_' && ((at > 0 && is_in_word(line, at - 1)) || is_in_word(line, end + length)))) {
                const std::string inside = line.substr(from, end - from);
                made += line[at] == '`' || depth > 3 ? inside : plain_line(inside, depth + 1);
                at = end + length;
                continue;
            }
        }
        made += line.substr(at, length);
        at += length;
    }
    return made;
}

static size_t heading(const std::string &line)          // How long its mark is
{
    const size_t marks = line.find_first_not_of('#');
    return marks != std::string::npos && marks >= 1 && marks <= 6 && line[marks] == ' ' ? marks : 0;
}

static std::string without_marks(const std::string &text, bool &title)
{
    title = heading(text) && text.find('\n') == std::string::npos;
    std::string all;
    for (size_t from = 0; from <= text.size();) {
        const size_t end = std::min(text.find('\n', from), text.size());
        std::string line = text.substr(from, end - from);
        if (const size_t marks = heading(line)) {
            line.erase(0, std::min(line.find_first_not_of(' ', marks), line.size()));
        }
        const size_t mark = line.find_first_not_of(' ');
        if (mark != std::string::npos && mark < 10 && (line[mark] == '-' || line[mark] == '*' || line[mark] == '+') && mark + 1 < line.size() && line[mark + 1] == ' ') {
            line.replace(mark, std::min(line.find_first_not_of(' ', mark + 1), line.size()) - mark, "• ");
        }
        all += (from ? "\n" : "") + plain_line(line);
        from = end + 1;
    }
    return all;
}

// --- Parts --------------------------------------------------------------------------------------------------------

// The words in something, for a button that has only words, and its icon
static void words_in(const Entry &entry, std::string &words, std::string &names, std::string &icon)
{
    const bool avatar = entry.component == "avatar";
    const JsonValue *said = entry.options.find(avatar ? "name" : "text"), *drawn = entry.options.find("icon");
    said = said || avatar ? said : entry.options.find("label");
    if (said && said->is(Is::Text) && !said->text.empty()) {
        std::string &to = avatar ? names : words;
        to += (to.empty() ? "" : " ") + said->text;
    }
    if (icon.empty() && drawn && drawn->is(Is::Text)) {
        icon = drawn->text;
    }
    for (const Entry &one : entry.children) {
        words_in(one, words, names, icon);
    }
}

// The name of an icon in words: shoppingCart is "Shopping cart"
static std::string icon_words(const std::string &name)
{
    std::string words;
    for (size_t i = 0; i < name.size(); i++) {
        const bool capital = name[i] >= 'A' && name[i] <= 'Z', after = i > 0 && ((name[i - 1] >= 'a' && name[i - 1] <= 'z') || (name[i - 1] >= '0' && name[i - 1] <= '9'));
        words += capital && after ? " " : "";
        words += capital ? static_cast<char>(name[i] + 32) : name[i];
    }
    if (!words.empty() && words[0] >= 'a' && words[0] <= 'z') {
        words[0] = static_cast<char>(words[0] - 32);
    }
    return words;
}

// A date and a time in one text: 2026-12-24T18:05Z. What there isn't is empty
struct When {
    std::string day{}, time{}, after{};
};
static bool is_like(const std::string &text, size_t at, const char *form)      // 0 stands for a digit
{
    for (; *form; form++, at++) {
        if (at >= text.size() || (*form == '0' ? text[at] < '0' || text[at] > '9' : text[at] != *form)) {
            return false;
        }
    }
    return true;
}
static When read_when(const std::string &text)
{
    When all;
    size_t at = 0;
    if (is_like(text, 0, "0000-00-00")) {
        all.day = text.substr(0, 10);
        at = 10;
    }
    if (at == text.size()) {
        return all;
    }
    at += text[at] == 'T' || text[at] == ' ';
    if (!is_like(text, at, "00:00") || text.find('\n', at) != std::string::npos) {
        return {};
    }
    all.time = text.substr(at, 5);
    all.after = text.substr(at + 5);
    return all;
}

static bool has(const JsonValue &raw, const char *key, const char *value)
{
    const JsonValue *one = raw.find(key);
    return one && one->is(Is::Text) && one->text == value;
}
static bool is_on(const JsonValue &raw, const char *key)
{
    const JsonValue *one = raw.find(key);
    return one && one->is(Is::Bool) && one->on;
}

static const Property VALUE = {"value", nullptr, Type::String}, VALUES = {"value", nullptr, Type::Strings}, NUMBER = {"value", nullptr, Type::Number}, YES = {"value", nullptr, Type::Bool}, URL = {"url", nullptr, Type::Picture};

// --- All of them --------------------------------------------------------------------------------------------------

// What a person set, or else what the agent said
std::optional<JsonValue> Engine::now_of(const Said &said, const Shown &one, Making &making, const Property &property, Sees sees)
{
    const JsonValue *own = own_of(making.surface, one.key, property.key);
    return own ? std::optional<JsonValue>(*own) : value(said.raw.find(property.key), property, said.id + "." + property.key, property.key, one, making, false, sees);
}

static void put(Entry &entry, const char *option, std::optional<std::string> value)
{
    if (value) {
        entry.options.add(option, std::move(*value));
    }
}

// Those that have nothing in them
void Engine::basic_leaf(const Said &said, const Shown &one, Making &making, Entries &to)
{
    Surface &surface = making.surface;
    const JsonValue &raw = said.raw;
    const std::string name = said.kind->name;
    const auto words = [&](const char *key) { return text(raw.find(key), said.id + "." + key, one, making); };
    const auto now = [&](const Property &property, Sees sees = Sees::Nothing) { return now_of(said, one, making, property, sees); };
    const auto labelled = [&](Entry &entry) { entry.called = called(said, one, making); };
    if (name == "Text") {
        bool title = false;
        Entry entry = this->entry("text", said, one);
        entry.options.add("text", without_marks(words("text").value_or(std::string()), title));
        const bool muted = has(raw, "variant", "caption");
        if (muted || title) {
            entry.options.add(muted ? "muted" : "title", true);
        }
        to.push_back(std::move(entry));
    } else if (name == "Icon") {
        const JsonValue *icon = raw.find("name");
        Got got;
        std::string why;
        if (icon->find("svgPath")) {
            return;
        }
        if (!find(*icon, context(surface, one), got, why)) {
            note(making, "EXPRESSION_ERROR", said.id + ".name", filled(wrong::BOUND, {{"name", said.id + ".name"}, {"why", why}}));
            return;
        }
        const std::string called = got.get() ? as_text(*got.get()) : std::string();
        if (called.empty()) {
            return;
        }
        Entry entry = this->entry("avatar", said, one);
        entry.options.add("name", icon_words(called));
        for (const Pair *known = ICONS; known->first; known++) {
            if (called == known->first) {
                entry.options.add("icon", known->second);
            }
        }
        labelled(entry);
        to.push_back(std::move(entry));
    } else if (name == "Image") {
        Entry entry = this->entry("avatar", said, one);
        entry.options.add("name", words("description").value_or(std::string()));
        if (std::optional<JsonValue> picture = value(raw.find("url"), URL, said.id + ".url", "url", one, making)) {
            entry.options.add("picture", std::move(*picture));
        }
        if (!has(raw, "variant", "icon") && !has(raw, "variant", "avatar")) {
            entry.options.add("size", "large");
        }
        labelled(entry);
        to.push_back(std::move(entry));
    } else if (name == "Video" || name == "AudioPlayer") {
        const bool sound = name == "AudioPlayer";
        const std::string about = sound ? words("description").value_or(std::string()) : std::string();
        if (!about.empty()) {
            to.push_back(entry("text", said, one, "label"));
            to.back().options.add("text", about);
        }
        to.push_back(entry("text", said, one));
        to.back().options.add("text", sound ? word::NO_SOUND : word::NO_VIDEO).add("muted", true);
    } else if (name == "Divider") {
        if (!has(raw, "axis", "vertical")) {
            to.push_back(entry("divider", said, one));
        }
    } else if (name == "TextField") {
        const bool secret = has(raw, "variant", "obscured");
        const JsonValue *path = raw.find("value")->find("@path");
        Way way;
        if (secret && path && path->is(Is::Text) && way_to(path->text, one.scope, way)) {
            remember(surface.secrets, path_of(way));
        }
        Entry entry = this->entry(secret ? "secret_field" : "text_field", said, one);
        put(entry, "label", words("label"));
        const std::optional<JsonValue> value = now(VALUE, secret ? Sees::All : Sees::Nothing);
        entry.options.add("value", value ? *value : JsonValue(""));
        put(entry, "placeholder", words("placeholder"));
        if (has(raw, "variant", "number")) {
            entry.options.add("kind", "number");
        }
        entry.options.add("on_change", true);
        labelled(entry);
        to.push_back(std::move(entry));
        add_checks(said, one, making, to);
    } else if (name == "CheckBox") {
        Entry entry = this->entry("checkbox", said, one);
        put(entry, "label", words("label"));
        const std::optional<JsonValue> on = now(YES);
        entry.options.add("on", on ? *on : JsonValue(false)).add("on_change", true);
        labelled(entry);
        to.push_back(std::move(entry));
        add_checks(said, one, making, to);
    } else if (name == "Slider") {
        Entry entry = this->entry("slider", said, one);
        put(entry, "label", words("label"));
        const JsonValue *min = raw.find("min"), *steps = raw.find("steps");
        const double low = min ? min->number : 0, high = raw.find("max")->number;
        const std::optional<JsonValue> value = now(NUMBER);
        entry.options.add("min", low).add("max", high).add("step", steps && steps->number ? (high - low) / steps->number : 1.0).add("value", value ? *value : JsonValue()).add("on_change", true);
        labelled(entry);
        to.push_back(std::move(entry));
        add_checks(said, one, making, to);
    } else if (name == "ChoicePicker") {
        basic_picker(said, one, making, to);
    } else if (name == "DateTimeInput") {
        basic_moment(said, one, making, to);
    }
}

// One of several is one component, which goes by how many there are and how long they are. Several at once is a component for each
void Engine::basic_picker(const Said &said, const Shown &one, Making &making, Entries &to)
{
    const JsonValue &raw = said.raw;
    const auto words = [&](const char *key) { return text(said.raw.find(key), said.id + "." + key, one, making); };
    const std::optional<JsonValue> value = now_of(said, one, making, VALUES);
    const std::vector<JsonValue> &options = raw.find("options")->items;
    const auto is_chosen = [&](const std::string &id) { return value && std::any_of(value->items.begin(), value->items.end(), [&](const JsonValue &one) { return one.is(Is::Text) && one.text == id; }); };
    const std::optional<std::string> label = words("label");
    JsonValue choices = JsonValue::list();
    int chosen = -1, longest = 0;
    for (size_t i = 0; i < options.size(); i++) {
        const std::string id = options[i].find("value")->text, its = text(options[i].find("label"), said.id + ".options." + std::to_string(i) + ".label", one, making).value_or(std::string());
        chosen = chosen < 0 && is_chosen(id) ? static_cast<int>(i) : chosen;
        longest = LV_MAX(longest, letters_in(its));
        JsonValue choice = JsonValue::object();
        choices.items.push_back(std::move(choice.add("id", id).add("label", its)));
    }
    const bool chips = has(raw, "displayStyle", "chips");
    Entries made;
    if (has(raw, "variant", "multipleSelection")) {
        if (label && !label->empty()) {
            made.push_back(entry("text", said, one, "label"));
            made.back().options.add("text", *label).add("muted", true);
        }
        Entries each;
        for (size_t i = 0; i < options.size(); i++) {
            each.push_back(entry(chips ? "chip" : "checkbox", said, one, std::to_string(i + 1).c_str()));
            each.back().options.add("label", *choices.items[i].find("label")).add("on", is_chosen(choices.items[i].find("id")->text)).add("on_change", true);
        }
        if (chips) {
            made.push_back(entry("in_a_row", said, one, "row"));
            made.back().has_children = true;
            made.back().children = std::move(each);
        } else {
            std::move(each.begin(), each.end(), std::back_inserter(made));
        }
    } else {
        Entry entry = this->entry(is_on(raw, "filterable") ? "combo_box" : chips || (options.size() <= 3 && longest <= 12) ? "segmented" : options.size() <= 6 ? "radio" : "select", said, one);
        put(entry, "label", label);
        entry.options.add("choices", std::move(choices)).add("chosen", chosen).add("on_change", true);
        made.push_back(std::move(entry));
    }
    if (!made.empty() && made[0].component != "text") {
        made[0].called = called(said, one, making);
    }
    std::move(made.begin(), made.empty() ? made.end() : made.end() - 1, std::back_inserter(to));
    if (!made.empty()) {
        to.push_back(std::move(made.back()));
        add_checks(said, one, making, to);
    }
}

// A date, a time, or one of each
void Engine::basic_moment(const Said &said, const Shown &one, Making &making, Entries &to)
{
    const JsonValue &raw = said.raw;
    const auto words = [&](const char *key) { return text(said.raw.find(key), said.id + "." + key, one, making); };
    const std::optional<JsonValue> value = now_of(said, one, making, VALUE);
    const When when = read_when(value ? value->text : std::string());
    const bool time = is_on(raw, "enableTime"), date = is_on(raw, "enableDate") || !time;
    const std::optional<std::string> label = words("label"), least = words("min"), most = words("max");
    Entries made;
    if (date) {
        made.push_back(entry("date_field", said, one, time ? "date" : ""));
        JsonValue &options = made.back().options;
        put(made.back(), "label", label);
        options.add("value", when.day);
        for (const auto &[option, end] : {std::pair("first", least), std::pair("last", most)}) {
            if (end && is_like(*end, 0, "0000-00-00")) {
                options.add(option, end->substr(0, 10));
            }
        }
        options.add("allow_empty", true).add("on_change", true);
    }
    if (time) {
        made.push_back(entry("time_picker", said, one, date ? "time" : ""));
        put(made.back(), "label", label);
        const auto number = [&](size_t at) { return when.time.empty() ? 0 : atoi(when.time.substr(at, 2).c_str()); };
        made.back().options.add("hour", number(0)).add("minute", number(3)).add("step", 1).add("on_change", true);
    }
    made[0].called = called(said, one, making);
    if (made.size() > 1) {
        to.push_back(std::move(made[0]));
    }
    to.push_back(std::move(made.back()));
    add_checks(said, one, making, to);
}

Entry Engine::basic_tabs(const Said &said, const Shown &one, Making &making, int &at)
{
    const std::vector<JsonValue> &tabs = said.raw.find("tabs")->items;
    const JsonValue *own = own_of(making.surface, one.key, "chosen");
    at = LV_CLAMP(0, own ? to_whole(own->number) : 0, static_cast<int>(tabs.size()) - 1);
    JsonValue choices = JsonValue::list();
    for (size_t i = 0; i < tabs.size(); i++) {
        JsonValue choice = JsonValue::object();
        choices.items.push_back(std::move(choice.add("label", text(tabs[i].find("title"), said.id + ".tabs." + std::to_string(i) + ".title", one, making).value_or(std::string()))));
    }
    Entry column = entry("in_a_column", said, one), bar = entry("tabs", said, one, "tabs");
    bar.options.add("choices", std::move(choices)).add("chosen", at).add("on_change", true);
    column.has_children = true;
    column.children.push_back(std::move(bar));
    return column;
}

// What opens a modal: a button does it besides what it does, and in place of anything else there is a button with its words
void Engine::basic_trigger(const Said &said, const Shown &one, Entries &trigger)
{
    if (trigger.empty()) {
        return;
    }
    if (trigger[0].component == "button" || trigger[0].component == "icon_button") {
        trigger[0].teller.opens = one.key;
        return;
    }
    std::string label, names, icon;
    words_in(trigger[0], label, names, icon);
    Entry button = entry("button", said, one, "open");
    button.options.add("label", label.empty() ? names : label);
    if (!icon.empty()) {
        button.options.add("icon", icon);
    }
    button.options.add("variant", "soft").add("tone", "neutral").add("on_press", true);
    trigger[0] = std::move(button);
}

void Engine::basic_button(const Said &said, const Shown &one, const Entries &content, Making &making, Entries &to)
{
    const JsonValue &raw = said.raw;
    std::string label, names, icon;
    if (!content.empty()) {
        words_in(content[0], label, names, icon);
    }
    const Verdict found = check(said, one, making.surface, &making);
    const bool primary = has(raw, "variant", "primary"), only_icon = !icon.empty() && content[0].component == "avatar";
    Entry entry = this->entry(only_icon ? "icon_button" : "button", said, one);
    if (!icon.empty()) {
        entry.options.add("icon", icon);
    }
    entry.options.add("label", label.empty() ? names : label).add("variant", primary ? "solid" : has(raw, "variant", "borderless") ? "ghost" : "soft");
    if (!only_icon) {                                   // One with only an icon has its tone by its variant
        primary ? entry.options.add("primary", true) : entry.options.add("tone", "neutral");
    }
    if (!found.valid) {
        entry.options.add("disabled", true).add("why_disabled", found.why);
    }
    entry.options.add("on_press", true);
    entry.called = called(said, one, making);
    to.push_back(std::move(entry));
}

void Engine::build_basic(const Said &said, const Shown &one, int depth, Making &making, Entries &to)
{
    const JsonValue &raw = said.raw;
    const std::string name = said.kind->name;
    if (name == "Row" || name == "Column" || name == "List" || name == "Card") {
        const bool row = name == "Row" || has(raw, "direction", "horizontal");
        to.push_back(entry(name == "Card" ? "card" : row ? "in_a_row" : said.id == "root" ? "page" : "in_a_column", said, one));
        Entry &made = to.back();
        made.has_children = true;
        if (name == "Card") {
            build(raw.find("child")->text, one, depth + 1, making, made.children);
        } else {
            inside(raw.find("children"), one, depth, making, said.id + ".children", made.children);
        }
    } else if (name == "Tabs") {
        int at = 0;
        to.push_back(basic_tabs(said, one, making, at));
        build(raw.find("tabs")->items[static_cast<size_t>(at)].find("child")->text, one, depth + 1, making, to.back().children);
    } else if (name == "Modal") {
        build(raw.find("trigger")->text, one, depth + 1, making, to);
        basic_trigger(said, one, to);
        const JsonValue *open = own_of(making.surface, one.key, "open");
        if (open && open->on) {
            to.push_back(entry("sheet", said, one, "sheet"));
            to.back().options.add("on_closed", true);
            to.back().has_children = true;
            build(raw.find("content")->text, one, depth + 1, making, to.back().children);
        }
    } else if (name == "Button") {
        Entries content;
        build(raw.find("child")->text, one, depth + 1, making, content);
        basic_button(said, one, content, making, to);
    } else {
        basic_leaf(said, one, making, to);
    }
}

void Engine::tell_basic(const Doing &doing, const std::string &part, const JsonValue &args)
{
    const std::string name = doing.said.kind->name;
    const JsonValue &raw = doing.said.raw, *bound = raw.find("value");
    const JsonValue first = args.items.empty() ? JsonValue() : args.items[0];
    Making making{doing.surface};
    const auto now = [&](const Property &property) {
        const JsonValue *own = own_of(doing.surface, doing.one.key, property.key);
        const std::optional<JsonValue> found = own ? std::optional<JsonValue>(*own) : value(raw.find(property.key), property, "", property.key, doing.one, making);
        return found ? *found : JsonValue();
    };
    for (const char *option : {"value", "on", "chosen", "hour", "minute"}) {        // What a person sets in one of these
        _shows.options.emplace_back(option, option == std::string("minute") && args.items.size() > 1 ? args.items[1] : first);
    }
    if (name == "Tabs") {
        keep(doing, "chosen", nullptr, first);
    } else if (name == "Modal") {
        keep(doing, "open", nullptr, part == "open");
    } else if (name == "Button") {
        act(doing, *raw.find("action"), JsonValue::object());
    } else if (name == "TextField" || name == "CheckBox" || name == "Slider") {
        keep(doing, "value", bound, first);
    } else if (name == "ChoicePicker") {
        const std::vector<JsonValue> &options = raw.find("options")->items;
        JsonValue all = JsonValue::list();
        if (part.empty()) {
            const int at = first.is(Is::Number) ? to_whole(first.number) : -1;
            if (at >= 0 && at < static_cast<int>(options.size())) {
                all.items.push_back(*options[static_cast<size_t>(at)].find("value"));
            }
        } else {
            const JsonValue before = now(VALUES);
            for (size_t i = 0; i < options.size(); i++) {
                const JsonValue &id = *options[i].find("value"), &its = *options[static_cast<size_t>(LV_CLAMP(1, atoi(part.c_str()), static_cast<int>(options.size())) - 1)].find("value");
                if (same(id, its) ? is_yes(first) : std::any_of(before.items.begin(), before.items.end(), [&](const JsonValue &one) { return same(one, id); })) {
                    all.items.push_back(id);
                }
            }
        }
        keep(doing, "value", bound, std::move(all));
    } else if (name == "DateTimeInput") {
        const JsonValue before = now(VALUE);
        When when = read_when(before.text);
        const bool time = is_on(raw, "enableTime"), date = is_on(raw, "enableDate") || !time;
        if (part == "time" || (time && !date)) {
            const JsonValue second = args.items.size() > 1 ? args.items[1] : JsonValue();
            when.time = digits(to_whole(first.number), 2) + ":" + digits(to_whole(second.number), 2);
        } else {
            when.day = as_text(first);
        }
        // While there is no day, a time that is set makes no value
        const std::string both = when.day.empty() ? std::string() : when.day + "T" + (when.time.empty() ? "00:00" : when.time) + when.after;
        const std::string value = date && time ? both : date ? when.day : when.time + when.after;
        keep(doing, "value", bound, value);
    }
}

} // namespace arx::a2ui
