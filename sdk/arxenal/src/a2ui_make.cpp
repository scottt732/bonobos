#include "a2ui_make.hpp"

#include <cstdio>

namespace arx::a2ui {

using Is = JsonValue::Kind;

// --- What is told -------------------------------------------------------------------------------------------------

void add_to(JsonValue &args, const std::vector<std::string> &texts)
{
    JsonValue all = JsonValue::list();
    all.items.assign(texts.begin(), texts.end());
    args.items.push_back(std::move(all));
}

void add_to(JsonValue &args, const PickedColor &color)
{
    char text[16];
    snprintf(text, sizeof(text), "#%06X", static_cast<unsigned>(color.rgb & 0xFFFFFF));
    args.items.emplace_back(text);
    for (const int part : {color.hue, color.saturation, color.light, color.alpha}) {
        add_to(args, part);
    }
}

static JsonValue number(float value)
{
    JsonValue all = JsonValue::list();
    add_to(all, value);
    return all.items[0];
}
static JsonValue number(Maybe value) { return value ? number(*value) : JsonValue(); }

void add_to(JsonValue &args, const std::vector<RollNote> &notes)
{
    JsonValue all = JsonValue::list();
    for (const RollNote &one : notes) {
        JsonValue note = JsonValue::object();
        all.items.push_back(std::move(note.add("id", one.id).add("note", one.note).add("at", number(one.at)).add("length", number(one.length)).add("velocity", one.velocity)));
    }
    args.items.push_back(std::move(all));
}

void add_to(JsonValue &args, const RollEdit &edit)
{
    JsonValue parts = JsonValue::list(), all = JsonValue::object();
    add_to(parts, edit.ids), add_to(parts, edit.before), add_to(parts, edit.after);
    args.items.push_back(std::move(all.add("ids", parts.items[0]).add("before", parts.items[1]).add("after", parts.items[2])));
}

void add_to(JsonValue &args, const MpeNote &note)
{
    JsonValue all = JsonValue::object();
    all.add("finger", note.finger).add("note", note.note).add("channel", note.channel).add("velocity", note.velocity).add("bend", number(note.bend)).add("slide", number(note.slide)).add("pressure", number(note.pressure)).add("lift", note.lift);
    args.items.push_back(std::move(all));
}

void add_to(JsonValue &args, const SurfaceTouch &touch)
{
    JsonValue all = JsonValue::object();
    all.add("finger", touch.finger).add("on", touch.on).add("note", touch.note).add("x", number(touch.x)).add("y", number(touch.y)).add("pressure", number(touch.pressure)).add("speed", number(touch.speed));
    args.items.push_back(std::move(all));
}

// --- Reading ------------------------------------------------------------------------------------------------------

bool Maker::changed(std::initializer_list<const char *> options)
{
    bool any = false;
    for (const char *one : options) {
        const auto found = std::find(changes.begin(), changes.end(), one);
        if (found != changes.end()) {
            changes.erase(found);
            any = true;
        }
    }
    return any;
}

void Maker::get(const JsonValue &value, uint32_t &to)
{
    if (!value.is(Is::Text)) {
        to = static_cast<uint32_t>(LV_CLAMP(0.0, value.number, 4e9));
        return;
    }
    to = 0;                                     // #RRGGBB, and what comes after that is how solid it is
    for (size_t i = 1; i < 7 && i < value.text.size(); i++) {
        const char one = value.text[i];
        to = to * 16 + static_cast<uint32_t>(one <= '9' ? one - '0' : (one | 32) - 'a' + 10);
    }
}

void Maker::get(const JsonValue &value, ValueScale &to)
{
    if (!value.is(Is::List)) {
        to = value.is(Is::Null) ? ValueScale() : ValueScale(value.text == "log" ? ScaleKind::Log : ScaleKind::Even);
        return;
    }
    std::vector<ScalePoint> points;
    for (const JsonValue &one : value.items) {
        const JsonValue *at = one.find("at"), *is = one.find("value");
        points.push_back({at ? at->number : 0, is ? is->number : 0});
    }
    to = ValueScale(std::move(points));
}

void fill(Maker &m, ListItem &o);
void fill(Maker &m, DisabledPart &o);
void fill(Maker &m, PartName &o);
void Maker::item(ListOptions &o)
{
    auto items = std::make_shared<std::vector<ListItem>>();
    read("items", *items);
    o.count = static_cast<int>(items->size());
    o.item = [items](int i) { return (*items)[static_cast<size_t>(i)]; };
}

void Maker::marked(CalendarOptions &o)
{
    std::vector<std::string> texts;
    read("marked", texts);
    std::vector<Date> days(texts.size());
    for (size_t i = 0; i < texts.size(); i++) {
        dates::parse(texts[i], DateOrder::YearMonthDay, days[i]);
    }
    if (!days.empty()) {
        o.marked = [days](const Date &day) { return std::find(days.begin(), days.end(), day) != days.end(); };
    }
}

void Maker::list_of(SearchFieldOptions &o)
{
    for (const auto &[option, to] : points) {
        if (option == "list") {
            o.list = static_cast<List *>(to);
        }
    }
}

// A log that only got more lines goes on from there, and whoever reads further up stays where they are
void Maker::lines(LogView &log, const std::vector<std::string> &now)
{
    if (lines_there < 0) {
        log.clear();
    }
    for (size_t i = static_cast<size_t>(LV_MAX(0, lines_there)); i < now.size(); i++) {
        log.add(now[i]);
    }
}

// --- Making -------------------------------------------------------------------------------------------------------

Component *make_icon_button(Maker &m, Component *)
{
    const Icon *icon = m.of<const Icon *>("icon", nullptr);
    std::function<void()> on_press;
    m.read("on_press", on_press);
    return icon ? icon_button(m.in, *icon, m.of<std::string>("label", {}), std::move(on_press), m.of("variant", Variant::Soft), m.of("size", Size::Medium)).get() : nullptr;
}
Component *make_spinner(Maker &m, Component *) { return spinner(m.in, m.of("size", Size::Medium)).get(); }
Component *make_skeleton(Maker &m, Component *) { return skeleton(m.in, m.of("shape", SkeletonShape::Line), m.of("width", FILL), m.of("height", 0)).get(); }
Component *make_section(Maker &m, Component *) { return section(m.in, m.of<std::string>("label", {}), m.of<std::string>("value", {})).get(); }
Component *make_divider(Maker &m, Component *) { return divider(m.in, m.of<std::string>("label", {})).get(); }
static void fill(Maker &m, Moment &o) { m.read("title", o.title), m.read("detail", o.detail), m.read("time", o.time), m.read("tone", o.tone), m.read("done", o.done); }
void fill(Maker &m, Choice &o);
Component *make_timeline(Maker &m, Component *) { return timeline(m.in, m.of<std::vector<Moment>>("moments", {})).get(); }
Component *make_steps(Maker &m, Component *) { return steps(m.in, m.of<std::vector<std::string>>("steps", {}), m.of("now", 0)).get(); }
Component *make_dots(Maker &m, Component *) { return dots(m.in, m.of("count", 0), m.of("now", 0)).get(); }
Component *make_breadcrumb(Maker &m, Component *)
{
    std::function<void(int)> on_change;
    m.read("on_change", on_change);
    return breadcrumb(m.in, m.of<std::string>("label", {}), m.of<std::vector<Choice>>("path", {}), std::move(on_change)).get();
}

static Component *about(const Maker &m)
{
    const auto found = std::find_if(m.points.begin(), m.points.end(), [](const auto &one) { return one.first == "about"; });
    return found == m.points.end() ? nullptr : found->second;
}
Component *make_popover(Maker &m, Component *)
{
    std::function<void()> on_closed;
    m.read("on_closed", on_closed);
    Component *to = about(m);
    return to ? popover(*to, m.of("width", 0), std::move(on_closed)).get() : nullptr;
}
Component *make_hint(Maker &m, Component *)
{
    Component *to = about(m);
    return to ? hint(*to, m.of<std::string>("text", {}), m.of<uint32_t>("ms", 2500)).get() : nullptr;
}

Component *make_component(const Kind &kind, Maker &m, const std::string &called)
{
    Component *one = MAKING[&kind - KINDS].make(m, nullptr);
    if (!one || !one->alive()) {
        return nullptr;
    }
    if (!called.empty()) {
        one->name(called);
    }
    const std::string name = kind.component;
    if (name == "icon_button" || name == "breadcrumb") {        // What all controls take, and these have no struct for
        one->set_learning(m.of("learning", false));
        if (m.of("disabled", false)) {
            one->set_enabled(false, m.of<std::string>("why_disabled", {}));
        }
        if (m.of("hidden", false)) {
            one->set_hidden(true);
        }
    }
    return one;
}

bool change_component(const Kind &kind, Maker &m, Component &one, const std::string &called)
{
    if (const Making &making = MAKING[&kind - KINDS]; making.changes) {
        making.make(m, &one);
    }
    if (!one.together() && m.changed({"label"})) {      // One of several parts has its name in each of them, and is made anew
        one.set_label(m.of<std::string>("label", {}));
    }
    if (!called.empty()) {
        one.name(called);
    }
    if (m.changed({"disabled", "why_disabled"})) {
        one.set_enabled(!m.of("disabled", false), m.of<std::string>("why_disabled", {}));
    }
    if (m.changed({"disabled_parts"})) {
        one.set_disabled_parts(m.of<std::vector<DisabledPart>>("disabled_parts", {}));
    }
    if (m.changed({"part_names"})) {
        one.set_part_names(m.of<std::vector<PartName>>("part_names", {}));
    }
    if (m.changed({"hidden"})) {
        one.set_hidden(m.of("hidden", false));
    }
    if (m.changed({"learning"})) {
        one.set_learning(m.of("learning", false));
    }
    if (m.changed({"changed"})) {
        one.set_changed(m.of("changed", false));
    }
    const Property *now = option_of(kind, "now");
    if (now && now->type == Type::String && m.changed({"now"})) {       // Of dots and of steps it is a number, and which one they are at
        one.set_now(m.of<std::string>("now", {}));
    }
    return m.changes.empty() && one.alive();
}

lv_obj_t *content_of(const Kind &kind, Component &one)
{
    const std::string name = kind.component;
    return name == "page" ? static_cast<Page &>(one).content() : name == "card" ? static_cast<Card &>(one).content() : name == "accordion" ? static_cast<Accordion &>(one).content() : name == "sheet" ? static_cast<Sheet &>(one).content()
        : name == "popover" ? static_cast<Popover &>(one).content() : nullptr;
}

} // namespace arx::a2ui
