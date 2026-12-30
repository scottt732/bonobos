// sdks/esp-idf/xlinx/xlinx_core/src/protocol.cpp
#include "xlinx/protocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <tuple>
#include <utility>
#include "cJSON.h"

namespace xlinx {
namespace {

struct Json {
    cJSON *root;
    explicit Json(cJSON *r) : root(r) {}
    ~Json() { cJSON_Delete(root); }
    Json(const Json &) = delete;
    Json &operator=(const Json &) = delete;
};

std::string text_of(const cJSON *object, const char *name)
{
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
    return value ? value : "";
}

double number_of(const cJSON *object, const char *name, double otherwise)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) && std::isfinite(item->valuedouble) ? item->valuedouble : otherwise;
}

int int_of(const cJSON *object, const char *name, int otherwise)
{
    // Far from INT_MAX, so that adding turns can't overflow
    return static_cast<int>(std::clamp(number_of(object, name, otherwise), -1e9, 1e9));
}

bool bool_of(const cJSON *object, const char *name)
{
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(object, name));
}

/** Null for anything but a list: cJSON would go through the fields of an object as well. */
const cJSON *list_of(const cJSON *object, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsArray(item) ? item : nullptr;
}

/** None for anything but a list. What isn't text in it is left out. */
std::optional<std::vector<std::string>> texts_of(const cJSON *object, const char *name)
{
    const cJSON *list = list_of(object, name);
    if (!list) {
        return std::nullopt;
    }
    std::vector<std::string> texts;
    const cJSON *item = nullptr;
    cJSON_ArrayForEach(item, list) {
        if (cJSON_IsString(item)) {
            texts.emplace_back(item->valuestring);
        }
    }
    return texts;
}

/** Null if there is anything after it. */
cJSON *parse(const char *json, size_t len)
{
    const char *end = nullptr;
    Json root(cJSON_ParseWithLengthOpts(json, len, &end, false));
    while (root.root && end < json + len && (*end == ' ' || *end == '\n' || *end == '\r' || *end == '\t')) {
        ++end;
    }
    return root.root && end == json + len ? std::exchange(root.root, nullptr) : nullptr;
}

std::optional<Mark> mark_of(const cJSON *item)
{
    if (!cJSON_IsObject(item)) {
        return std::nullopt;
    }
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(item, "n");
    std::string boot = text_of(item, "boot");
    const double value = cJSON_IsNumber(n) ? n->valuedouble : -1;
    constexpr double MOST = 9007199254740991;   // Above it, JSON's numbers have gaps
    if (boot.empty() || !(value >= 0 && value <= MOST) || value != std::floor(value)) {
        return std::nullopt;
    }
    return Mark{std::move(boot), static_cast<uint32_t>(std::min<double>(value, UINT32_MAX))};    // More than all we sent is all of it
}

// One that this SDK doesn't know costs the word, and not the item
std::string item_state_of(const cJSON *item)
{
    static const std::set<std::string> known = {"active", "pending", "recording", "waiting", "failed", "done", "aside", "empty"};
    std::string state = text_of(item, "state");
    return known.count(state) ? state : "";
}

std::optional<bool> on_of(const cJSON *item)
{
    const cJSON *on = cJSON_GetObjectItemCaseSensitive(item, "on");
    return cJSON_IsBool(on) ? std::optional<bool>(cJSON_IsTrue(on)) : std::nullopt;
}

Preview preview_of(const cJSON *item)
{
    const cJSON *preview = cJSON_GetObjectItemCaseSensitive(item, "preview");
    Preview p{int_of(preview, "width", 0), int_of(preview, "height", 0), text_of(preview, "blurhash")};
    return p.width > 0 && p.height > 0 ? p : Preview{};
}

// Far more than any component has, and longer than any of their words
constexpr size_t MOST_LOOKS = 16;
constexpr size_t LONGEST_LOOK = 48;

Looks looks_of(const cJSON *item)
{
    Looks looks;
    const cJSON *from = cJSON_GetObjectItemCaseSensitive(item, "shown_as");
    if (!cJSON_IsObject(from)) {
        return looks;
    }
    const cJSON *look = nullptr;
    cJSON_ArrayForEach(look, from) {
        if (looks.size() == MOST_LOOKS || strlen(look->string) > LONGEST_LOOK) {
            continue;
        }
        if (cJSON_IsBool(look)) {
            looks.emplace_back(look->string, cJSON_IsTrue(look) != 0);
        } else if (cJSON_IsString(look) && strlen(look->valuestring) <= LONGEST_LOOK) {
            looks.emplace_back(look->string, std::string(look->valuestring));
        }
    }
    return looks;
}

std::optional<ShownAs> shown_as_of(const cJSON *item)
{
    Looks looks = looks_of(item);
    const auto at = std::find_if(looks.begin(), looks.end(), [](const auto &look) { return look.first == "component"; });
    const std::string *name = at == looks.end() ? nullptr : std::get_if<std::string>(&at->second);
    if (!name || name->empty()) {
        return std::nullopt;
    }
    std::string component = *name;
    looks.erase(at);
    return ShownAs{std::move(component), std::move(looks)};
}

constexpr size_t MOST_MARKS = 16;

// False without a range to show it in. For a Value, a Range or a Dial
std::optional<OtherUnit> other_unit_of(const cJSON *from)
{
    const cJSON *raw = cJSON_GetObjectItemCaseSensitive(from, "other_unit");
    const double decimals = number_of(raw, "decimals", -1);
    OtherUnit other{text_of(raw, "unit"), number_of(raw, "times", 0), number_of(raw, "plus", 0), 0};
    if (other.unit.empty() || other.times == 0 || decimals < 0 || decimals > 4 || decimals != std::floor(decimals)) {
        return std::nullopt;
    }
    other.decimals = static_cast<int>(decimals);
    return other;
}

template <typename T> bool read_range(const cJSON *from, T &v)
{
    v.min = number_of(from, "min", 0);
    v.max = number_of(from, "max", 0);
    v.step = number_of(from, "step", 1);
    if (v.max < v.min || v.step <= 0) {
        return false;
    }
    v.fast_step = std::max(v.step, number_of(from, "fast_step", v.step));
    v.value = std::clamp(number_of(from, "value", v.min), v.min, v.max);
    const cJSON *mark;
    cJSON_ArrayForEach(mark, cJSON_GetObjectItemCaseSensitive(from, "marks")) {
        if (cJSON_IsNumber(mark) && v.marks.size() < MOST_MARKS) {
            v.marks.push_back(mark->valuedouble);
        }
    }
    v.other_unit = other_unit_of(from);
    // No board counts so far, and a value never leaves its ends
    if (v.other_unit && !(std::max(std::fabs(v.min * v.other_unit->times), std::fabs(v.max * v.other_unit->times)) + std::fabs(v.other_unit->plus) < 2e9)) {
        v.other_unit.reset();
    }
    return true;
}

// Into its place: a board's stack has no room for copies
void range_into(std::optional<Range> &range, const cJSON *entry)
{
    const cJSON *from = cJSON_GetObjectItemCaseSensitive(entry, "range");
    if (!cJSON_IsObject(from) || !read_range(from, range.emplace())) {
        return range.reset();
    }
    range->affordance = text_of(from, "affordance");
    range->subject = text_of(from, "subject");
    range->unit = text_of(from, "unit");
    range->says = text_of(from, "says");
    range->assumed = bool_of(from, "assumed");
}

constexpr size_t MOST_OPTIONS = 32;

// One without an id can't be asked for. Then there are none: a drawing would say that there is nothing else
std::vector<Option> options_of(const cJSON *entry)
{
    std::vector<Option> options;
    const cJSON *one = nullptr;
    cJSON_ArrayForEach(one, cJSON_GetObjectItemCaseSensitive(entry, "options")) {
        if (options.size() == MOST_OPTIONS || text_of(one, "id").empty()) {
            return {};
        }
        options.push_back({text_of(one, "id"), text_of(one, "label"), bool_of(one, "on")});
    }
    return options;
}

std::vector<PanelEntry> entries_of(const cJSON *scene, const char *part = "entries")
{
    std::vector<PanelEntry> entries;
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, list_of(scene, part)) {
        PanelEntry e{text_of(entry, "id"), text_of(entry, "label"), on_of(entry), bool_of(entry, "enabled")};
        e.icon = text_of(entry, "icon");
        e.icon_alone = bool_of(entry, "icon_alone");
        e.reads = bool_of(entry, "reads");
        e.read_first = bool_of(entry, "read_first");
        e.assumed = bool_of(entry, "assumed");
        e.says = text_of(entry, "says");
        range_into(e.range, entry);
        e.shown_as = shown_as_of(entry);
        e.together = text_of(entry, "together");
        e.part = text_of(entry, "part");
        e.options = options_of(entry);
        entries.push_back(std::move(e));
    }
    return entries;
}

Gallery gallery_of(const cJSON *scene)
{
    Gallery g;
    g.affordance = text_of(scene, "affordance");
    const cJSON *items = list_of(scene, "items");
    const cJSON *item = nullptr;
    cJSON_ArrayForEach(item, items) {
        g.items.push_back({text_of(item, "id"), text_of(item, "label"), text_of(item, "image"), preview_of(item), on_of(item),
                           item_state_of(item)});
    }
    g.selected_index = int_of(scene, "selected_index", 0);
    g.window_start = int_of(scene, "window_start", 0);
    g.total = int_of(scene, "total", -1);
    g.more = bool_of(scene, "more");
    g.loading = bool_of(scene, "loading");
    g.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    g.app_away = bool_of(scene, "app_away");
    g.entries = entries_of(scene);
    return g;
}

Rows rows_of(const cJSON *scene)
{
    Rows r;
    r.affordance = text_of(scene, "affordance");
    r.prompt = text_of(scene, "prompt");
    const cJSON *item = nullptr;
    cJSON_ArrayForEach(item, list_of(scene, "items")) {
        const bool enabled = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(item, "enabled"));
        r.items.push_back({text_of(item, "id"), text_of(item, "label"), item_state_of(item), enabled, looks_of(item)});
    }
    r.shown_as = shown_as_of(scene);
    r.selected_index = int_of(scene, "selected_index", 0);
    r.window_start = int_of(scene, "window_start", 0);
    r.total = int_of(scene, "total", -1);
    r.more = bool_of(scene, "more");
    r.loading = bool_of(scene, "loading");
    r.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    r.app_away = bool_of(scene, "app_away");
    r.entries = entries_of(scene);
    return r;
}

// One that can't be drawn isn't here, and then none of the entries names it
std::vector<Together> together_of(const cJSON *scene, std::vector<PanelEntry> &entries)
{
    std::vector<Together> all;
    const cJSON *one = nullptr;
    cJSON_ArrayForEach(one, cJSON_GetObjectItemCaseSensitive(scene, "together")) {
        if (auto shown_as = shown_as_of(one); shown_as && !text_of(one, "id").empty()) {
            all.push_back({text_of(one, "id"), text_of(one, "label"), std::move(*shown_as)});
        }
    }
    for (PanelEntry &e : entries) {
        if (std::none_of(all.begin(), all.end(), [&](const Together &t) { return t.id == e.together; })) {
            e.together.clear();
            e.part.clear();
        }
    }
    return all;
}

Panel panel_of(const cJSON *scene)
{
    Panel p;
    p.title = text_of(scene, "title");
    p.text = text_of(scene, "text");
    p.cut = bool_of(scene, "cut");
    p.image = text_of(scene, "image");
    p.entries = entries_of(scene);
    p.together = together_of(scene, p.entries);
    p.selected_index = p.entries.empty() ? -1 : int_of(scene, "selected_index", -1);
    p.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    p.app_away = bool_of(scene, "app_away");
    p.editing = bool_of(scene, "editing");
    p.editing = p.edited() != nullptr;      // Without a range there is nothing to change
    return p;
}

std::optional<Dial> dial_of(const cJSON *item)
{
    Dial d;
    if (!cJSON_IsObject(item) || !read_range(item, d)) {
        return std::nullopt;
    }
    d.affordance = text_of(item, "affordance");
    d.subject = text_of(item, "subject");
    d.label = text_of(item, "label");
    d.unit = text_of(item, "unit");
    d.says = text_of(item, "says");
    d.assumed = bool_of(item, "assumed");
    d.enabled = bool_of(item, "enabled");
    d.needs_permission = !d.enabled && text_of(item, "needs") == "permission";
    d.why = d.enabled ? "" : text_of(item, "why");
    d.unknown = bool_of(item, "unknown");
    const std::string way = text_of(item, "takes_hold");
    d.takes_hold = way == "jump" ? TakesHold::JUMP : way == "scaled" ? TakesHold::SCALED : TakesHold::PICKUP;
    return d;
}

NamedButton named_of(const cJSON *item)
{
    NamedButton b;
    b.affordance = text_of(item, "affordance");
    b.option = text_of(item, "option");
    if (const cJSON *on = cJSON_GetObjectItemCaseSensitive(item, "on"); cJSON_IsBool(on)) {
        b.on = cJSON_IsTrue(on) != 0;
    }
    b.enabled = bool_of(item, "enabled");
    b.needs_permission = !b.enabled && text_of(item, "needs") == "permission";
    b.why = b.enabled ? "" : text_of(item, "why");
    return b;
}

// Nothing without a range to show it in
std::optional<Value> value_of(const cJSON *scene)
{
    Value v;
    v.affordance = text_of(scene, "affordance");
    v.subject = text_of(scene, "subject");
    v.title = text_of(scene, "title");
    v.caption = text_of(scene, "caption");
    const cJSON *tap = cJSON_GetObjectItemCaseSensitive(scene, "tap");
    if (std::string label = text_of(tap, "label"); !label.empty()) {
        const cJSON *on = cJSON_GetObjectItemCaseSensitive(tap, "on");
        v.tap = Tap{std::move(label), text_of(tap, "icon"), cJSON_IsBool(on) ? std::optional(cJSON_IsTrue(on) != 0) : std::nullopt, bool_of(tap, "enabled")};
    }
    v.image = text_of(scene, "image");
    if (!read_range(scene, v)) {
        return std::nullopt;
    }
    v.unit = text_of(scene, "unit");
    v.says = text_of(scene, "says");
    v.assumed = bool_of(scene, "assumed");
    v.unknown = bool_of(scene, "unknown");
    v.shown_as = shown_as_of(scene);
    v.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    v.app_away = bool_of(scene, "app_away");
    v.entries = entries_of(scene);
    return v;
}

std::optional<Notice> notice_of(const cJSON *scene)
{
    const cJSON *notice = cJSON_GetObjectItemCaseSensitive(scene, "notice");
    Notice n{text_of(notice, "id"), text_of(notice, "text"), bool_of(notice, "ok"), text_of(notice, "opens"),
             text_of(notice, "needs") == "permission"};
    if (n.id.empty() || n.text.empty()) {
        return std::nullopt;
    }
    return n;
}

std::optional<Waiting> waiting_of(const cJSON *scene)
{
    const cJSON *waiting = cJSON_GetObjectItemCaseSensitive(scene, "waiting");
    Waiting w{int_of(waiting, "count", 0), bool_of(waiting, "urgent"), text_of(waiting, "opens")};
    if (w.count < 1) {
        return std::nullopt;
    }
    return w;
}

std::optional<Menu> menu_of(const cJSON *scene)
{
    const cJSON *menu = cJSON_GetObjectItemCaseSensitive(scene, "menu");
    if (!cJSON_IsObject(menu)) {
        return std::nullopt;
    }
    return Menu{text_of(menu, "label"), bool_of(menu, "open"), mark_of(cJSON_GetObjectItemCaseSensitive(menu, "ack"))};
}

std::string print(cJSON *root)
{
    char *text = cJSON_PrintUnformatted(root);
    std::string out = text ? text : "";
    cJSON_free(text);
    return out;
}

cJSON *input_object(const Mark &input)
{
    cJSON *mark = cJSON_CreateObject();
    cJSON_AddStringToObject(mark, "boot", input.boot.c_str());
    cJSON_AddNumberToObject(mark, "n", input.n);
    return mark;
}

std::string wrap(const char *name, const cJSON *value)
{
    Json root(cJSON_CreateObject());
    cJSON_AddItemToObject(root.root, name, cJSON_Duplicate(value, true));
    return print(root.root);
}

} // namespace

static std::optional<Sign> sign_of(const cJSON *scene)
{
    if (!bool_of(scene, "known")) {
        return std::nullopt;
    }
    Sign sign{bool_of(scene, "lit"), {}, text_of(scene, "text"), text_of(scene, "engine")};
    const std::string color = text_of(scene, "color");
    if (color.size() == 7 && color[0] == '#' && color.find_first_not_of("0123456789abcdef", 1) == std::string::npos) {
        uint32_t all = 0;
        for (const char c : color.substr(1)) {
            all = all << 4 | static_cast<uint32_t>(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        sign.color = all;
    }
    return sign;
}

double Heard::share_or(double otherwise) const
{
    if (!_said || !_said->value || !_said->min || !_said->max || !(*_said->min < *_said->max)) {
        return otherwise;
    }
    return std::clamp((*_said->value - *_said->min) / (*_said->max - *_said->min), 0.0, 1.0);
}

bool Heard::operator==(const Heard &other) const
{
    const auto all = [](const Said &s) { return std::tie(s.is_assumed, s.value, s.min, s.max, s.on, s.text); };
    return _said.has_value() == other._said.has_value() && (!_said || all(*_said) == all(*other._said));
}

std::optional<Heard> LastHeard::next(const std::string &id, const std::optional<std::map<std::string, Heard>> &all)
{
    if (!all && _last) {
        return std::nullopt;
    }
    Heard now;
    if (all) {
        const auto found = all->find(id);
        now = found != all->end() ? found->second : now;
    }
    if (_last == now) {
        return std::nullopt;
    }
    _last = now;
    return now;
}

void Tally::hear(const std::map<std::string, Count> &now)
{
    for (auto &[id, last] : _last) {
        last.is_heard = last.is_heard && now.count(id);
    }
    for (const auto &[id, count] : now) {
        const auto before = _last.find(id);
        if (before != _last.end() && before->second.count.of == count.of) {
            const Last &last = before->second;
            const bool goes_on = last.count.run == count.run;
            const uint64_t more = !goes_on ? count.count : count.count > last.count.count ? count.count - last.count.count : 0;
            if (more > 0) {
                Happened &all = _all[id];
                (goes_on && last.is_heard && last.count.since == count.since ? all.times : all.missed) += static_cast<uint32_t>(more);
            }
        }
        _last[id] = {count, true};
    }
}

std::optional<Follows> parse_follows(const char *json, size_t len)
{
    if (!json || len == 0) {
        return std::nullopt;
    }
    Json root(parse(json, len));
    const cJSON *heard = cJSON_GetObjectItemCaseSensitive(root.root, "heard");
    if (!cJSON_IsObject(heard)) {
        return std::nullopt;
    }
    Follows follows{text_of(root.root, "engine"), {}, {}};
    const cJSON *one = nullptr;
    cJSON_ArrayForEach(one, heard) {
        const auto number = [one](const char *name) {
            const cJSON *item = cJSON_GetObjectItemCaseSensitive(one, name);
            return cJSON_IsNumber(item) && std::isfinite(item->valuedouble) ? std::optional(item->valuedouble) : std::nullopt;
        };
        if (!one->string) {
            continue;
        }
        if (!bool_of(one, "known")) {
            follows.heard[one->string] = Heard();
            continue;
        }
        Heard::Said said;
        said.is_assumed = bool_of(one, "assumed");
        said.value = number("value");
        said.min = number("min");
        said.max = number("max");
        if (const cJSON *on = cJSON_GetObjectItemCaseSensitive(one, "on"); cJSON_IsBool(on)) {
            said.on = cJSON_IsTrue(on);
        }
        if (cJSON_IsString(cJSON_GetObjectItemCaseSensitive(one, "text"))) {
            said.text = text_of(one, "text");
        }
        follows.heard[one->string] = Heard(std::move(said));
        const std::optional<double> count = number("count");
        if (Count it{text_of(one, "of"), text_of(one, "run")}; !it.of.empty() && !it.run.empty() && count && *count >= 0 && *count <= 9007199254740991.0 && std::floor(*count) == *count) {
            it.count = static_cast<uint64_t>(*count);
            it.since = text_of(one, "since");
            follows.counts[one->string] = std::move(it);
        }
    }
    return follows;
}

std::optional<DeviceState> parse_device_state(const char *json, size_t len)
{
    std::optional<DeviceState> state(std::in_place);
    if (!parse_device_state(json, len, *state)) {
        state.reset();
    }
    return state;
}

/** One scene at a time on the stack of a small board: taken in here, all kinds of them would lie on it at once. */
template <typename Scene, typename Of> [[gnu::noinline]] static void take(Scene &into, const cJSON *scene, Of of)
{
    into = of(scene);
}

bool parse_device_state(const char *json, size_t len, DeviceState &state)
{
    if (!json || len == 0) {
        return false;
    }
    Json root(parse(json, len));
    if (!cJSON_IsObject(root.root)) {
        return false;
    }
    state.scene_id = text_of(root.root, "scene_id");
    state.depth = int_of(root.root, "scene_stack_depth", 0);
    const cJSON *scene = cJSON_GetObjectItemCaseSensitive(root.root, "scene");
    if (cJSON_IsObject(scene)) {
        state.scene_type = text_of(scene, "type");
        if (state.scene_type == "gallery") {
            take(state.gallery, scene, gallery_of);
        } else if (state.scene_type == "list" && cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(scene, "items"))) {
            take(state.rows, scene, rows_of);
        } else if (state.scene_type == "panel") {
            take(state.panel, scene, panel_of);
        } else if (state.scene_type == "value") {
            take(state.value, scene, value_of);
        } else if (state.scene_type == "sign") {
            take(state.sign, scene, sign_of);
        }
        const bool known = state.scene_type == "gallery" || state.scene_type == "list" || state.scene_type == "panel" ||
                           state.scene_type == "value";
        state.unreadable = known && !state.drawable();
        if (state.scene_id == "binding" && !known) {
            state.bound_app_id = text_of(scene, "bound_app_id");
            state.controls = texts_of(scene, "controls");
        }
        state.keys = entries_of(scene, "keys");
        state.of = text_of(scene, "of");
        state.view = text_of(scene, "view");
        state.is_private = bool_of(scene, "private");
        state.subject = text_of(scene, "subject");
        state.notice = notice_of(scene);
        state.waiting = waiting_of(scene);
        state.menu = menu_of(scene);
    } else {
        state.unreadable = true;
    }
    return true;
}

std::optional<DialsState> parse_dials(const char *json, size_t len)
{
    if (!json || len == 0) {
        return std::nullopt;
    }
    Json root(parse(json, len));
    if (!cJSON_IsObject(root.root)) {
        return std::nullopt;
    }
    DialsState state;
    state.binding_id = text_of(root.root, "binding_id");
    state.ack = mark_of(cJSON_GetObjectItemCaseSensitive(root.root, "ack"));
    const cJSON *dials = cJSON_GetObjectItemCaseSensitive(root.root, "dials");
    const cJSON *item = nullptr;
    cJSON_ArrayForEach(item, dials) {
        if (auto dial = dial_of(item); dial && item->string) {     // A list has no names
            state.dials[item->string] = std::move(*dial);
        }
    }
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(root.root, "buttons")) {
        if (item->string && cJSON_IsObject(item)) {
            state.buttons[item->string] = named_of(item);
        }
    }
    return state;
}

std::string Topics::engine_of(const std::string &topic, const std::string &end) const
{
    const std::string before = prefix + "/engine/", after = "/v1/" + end;
    if (topic.size() <= before.size() + after.size() || topic.compare(0, before.size(), before) != 0 ||
        topic.compare(topic.size() - after.size(), after.size(), after) != 0) {
        return "";
    }
    return topic.substr(before.size(), topic.size() - before.size() - after.size());
}

bool understands(const char *json, size_t len, const char *addition)
{
    Json root(parse(json, len));
    const auto known = texts_of(root.root, "understands");
    return known && std::find(known->begin(), known->end(), addition) != known->end();
}

// One byte that isn't UTF-8 would make the whole page unreadable, and a sensor may send anything
static std::string readable(const std::string &text, size_t most, size_t most_bytes)
{
    std::string out;
    size_t taken = 0;
    for (size_t i = 0; i < text.size();) {
        const auto at = [&](size_t n) { return n < text.size() ? static_cast<unsigned char>(text[n]) : 0U; };
        const unsigned first = at(i);
        const size_t size = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : (first & 0xF0) == 0xE0 ? 3 : first >= 0xF0 && first < 0xF5 ? 4 : 0;
        bool good = size > 0 && first >= 0x20 && first != 0x7F;
        for (size_t n = 1; good && n < size; ++n) {
            good = (at(i + n) & 0xC0) == 0x80;
        }
        // Longer than it need be, half of a pair, or past the last character
        good = good && !(first == 0xE0 && at(i + 1) < 0xA0) && !(first == 0xED && at(i + 1) >= 0xA0) &&
               !(first == 0xF0 && at(i + 1) < 0x90) && !(first == 0xF4 && at(i + 1) >= 0x90) &&
               !(first == 0xC2 && at(i + 1) < 0xA0);    // Control characters, too
        if (!good) {
            ++i;
            continue;
        }
        if (++taken > most || (out.size() + size > most_bytes - 3 && out.size() + text.size() - i > most_bytes)) {
            return out + "…";
        }
        out.append(text, i, size);
        i += size;
    }
    return out;
}

static void add_icon(cJSON *entry, const std::string &icon)
{
    if (!icon.empty()) {
        cJSON_AddStringToObject(entry, "icon", icon.c_str());
    }
}

static const char *kind_of(Offer::Kind kind)
{
    switch (kind) {
    case Offer::Kind::Switch: return "toggle";
    case Offer::Kind::Number: return "range";
    case Offer::Kind::Choice: return "choice";
    case Offer::Kind::Button: break;
    }
    return "action";
}

static void add_offer(cJSON *list, const Offer &o)
{
    // A float has more digits than anybody has set
    const auto tidy = [](double v) { return std::floor(v * 1e4 + 0.5) / 1e4; };
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddItemToArray(list, entry);
    cJSON_AddStringToObject(entry, "id", o.id.c_str());
    cJSON_AddStringToObject(entry, "kind", kind_of(o.kind));
    cJSON_AddStringToObject(entry, "label", o.label.c_str());
    cJSON_AddTrueToObject(entry, "writes");
    add_icon(entry, o.icon);
    if (o.passing && (o.kind == Offer::Kind::Switch || o.kind == Offer::Kind::Number)) {
        cJSON_AddTrueToObject(entry, "passing");
    }
    cJSON *state = cJSON_AddObjectToObject(entry, "state");
    if (o.assumed && o.kind != Offer::Kind::Button) {
        cJSON_AddTrueToObject(state, "assumed");
    }
    const auto is_option = [&o](const std::string &id) {
        return std::any_of(o.options.begin(), o.options.end(), [&id](const auto &one) { return one.id == id; });
    };
    if (o.kind == Offer::Kind::Switch) {
        if (o.on) {
            cJSON_AddBoolToObject(state, "on", *o.on);
        }
        if (o.on_first) {
            cJSON_AddBoolToObject(state, "default", *o.on_first);
        }
    } else if (o.kind == Offer::Kind::Number) {
        if (o.value && std::isfinite(*o.value)) {
            cJSON_AddNumberToObject(state, "value", tidy(*o.value));
        }
        cJSON_AddNumberToObject(state, "min", tidy(o.min));
        cJSON_AddNumberToObject(state, "max", tidy(o.max));
        cJSON_AddNumberToObject(state, "step", tidy(o.step));
        if (o.back_to) {
            cJSON_AddNumberToObject(state, "default", tidy(*o.back_to));
        }
        if (!o.unit.empty()) {
            cJSON_AddStringToObject(state, "unit", o.unit.c_str());
        }
        if (!o.measures.empty()) {
            cJSON_AddStringToObject(state, "measures", o.measures.c_str());
        }
    } else if (o.kind == Offer::Kind::Choice) {
        cJSON *options = cJSON_AddArrayToObject(state, "options");
        for (const Offer::Option &option : o.options) {
            cJSON *one = cJSON_CreateObject();
            cJSON_AddItemToArray(options, one);
            cJSON_AddStringToObject(one, "id", option.id.c_str());
            cJSON_AddStringToObject(one, "label", option.label.c_str());
        }
        if (o.selected) {
            cJSON_AddItemToObject(state, "selected", is_option(*o.selected) ? cJSON_CreateString(o.selected->c_str()) : cJSON_CreateNull());
        }
        if (is_option(o.option_first)) {
            cJSON_AddStringToObject(state, "default", o.option_first.c_str());
        }
    }
}

std::optional<Operation> parse_operation(const std::string &offer, const char *json, size_t len)
{
    if (!json || len == 0) {
        return std::nullopt;
    }
    Json root(parse(json, len));
    Operation o{offer, text_of(root.root, "op"), text_of(root.root, "correlation_id"), {}, {}, {}, {}, {}};
    // It becomes a part of a topic
    if (o.correlation.empty() || o.correlation.size() > 64 || o.correlation.find_first_of("/+#") != std::string::npos) {
        return std::nullopt;
    }
    const cJSON *input = cJSON_GetObjectItemCaseSensitive(root.root, "input");
    o.device = text_of(input, "device_id");
    o.input = mark_of(input);
    const cJSON *args = cJSON_GetObjectItemCaseSensitive(root.root, "args");
    if (const cJSON *on = cJSON_GetObjectItemCaseSensitive(args, "on"); cJSON_IsBool(on)) {
        o.on = cJSON_IsTrue(on);
    }
    const auto number = [args](const char *name) -> std::optional<double> {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(args, name);
        return cJSON_IsNumber(item) && std::isfinite(item->valuedouble) ? std::optional(item->valuedouble) : std::nullopt;
    };
    o.value = number("value");
    o.delta = number("delta");
    o.option = text_of(args, "option");
    return o;
}

std::string answer_payload(const char *error_key, const std::string &text)
{
    Json root(cJSON_CreateObject());
    cJSON_AddBoolToObject(root.root, "success", error_key == nullptr);
    if (error_key) {
        cJSON_AddStringToObject(root.root, "error_key", error_key);
    }
    if (const std::string words = readable(text, 64, 64); !words.empty()) {
        cJSON_AddStringToObject(root.root, "text", words.c_str());
    }
    return print(root.root);
}

std::string page_payload(const std::vector<Reading> &readings, const std::vector<Offer> &offers, const Applied &applied,
                         uint32_t seq, const std::string &run)
{
    if (readings.empty() && offers.empty()) {
        return "";
    }
    Json root(cJSON_CreateObject());
    cJSON_AddNumberToObject(root.root, "v", 1);
    cJSON_AddNumberToObject(root.root, "seq", seq);
    cJSON *list = cJSON_AddArrayToObject(root.root, "affordances");
    for (const Reading &r : readings) {
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddItemToArray(list, entry);
        cJSON_AddStringToObject(entry, "id", r.id.c_str());
        cJSON_AddStringToObject(entry, "kind", r.count ? "event" : "reading");
        cJSON_AddStringToObject(entry, "label", r.label.c_str());
        add_icon(entry, r.icon);
        if (r.count) {
            cJSON *state = cJSON_AddObjectToObject(entry, "state");
            cJSON_AddStringToObject(state, "run", run.c_str());
            cJSON_AddNumberToObject(state, "count", *r.count);
            continue;
        }
        if (r.past > 0) {
            cJSON_AddNumberToObject(cJSON_AddObjectToObject(entry, "past"), "every", r.past);
        }
        cJSON *state = cJSON_AddObjectToObject(entry, "state");
        const std::string text = readable(r.text, 24, 96);  // A small round screen has one line for it, beside the label
        if (text.find_first_not_of(' ') != std::string::npos) {
            cJSON_AddStringToObject(state, "value", text.c_str());
        } else if (r.value && std::isfinite(*r.value)) {
            const double scale = std::pow(10.0, r.decimals);
            const double rounded = std::floor(*r.value * scale + 0.5) / scale;
            char digits[32];
            const int size = std::snprintf(digits, sizeof digits, "%.*f", r.decimals, rounded == 0 ? 0 : rounded);  // Never "-0"
            if (size > 0 && static_cast<size_t>(size) < sizeof digits) {
                cJSON_AddStringToObject(state, "value", digits);    // As a text, so 21.0 doesn't turn into 21 beside 21.5
            } else {
                cJSON_AddNumberToObject(state, "value", rounded);
            }
        } else {
            cJSON_AddNullToObject(state, "value");
        }
        if (!r.unit.empty()) {
            cJSON_AddStringToObject(state, "unit", r.unit.c_str());
        }
        if (!r.measures.empty()) {
            cJSON_AddStringToObject(state, "measures", r.measures.c_str());
        }
    }
    for (const Offer &o : offers) {
        add_offer(list, o);
    }
    if (!applied.empty()) {
        cJSON *marks = cJSON_AddObjectToObject(root.root, "applied_input");
        for (const auto &[device, mark] : applied) {
            cJSON_AddItemToObject(marks, device.c_str(), input_object(mark));
        }
    }
    return print(root.root);
}

static void add_view(cJSON *payload, const std::string &view)
{
    if (!view.empty()) {
        cJSON_AddStringToObject(payload, "view", view.c_str());
    }
}

static void add_read(cJSON *payload, bool read)
{
    if (read) {
        cJSON_AddBoolToObject(payload, "read", true);
    }
}

std::string turn_payload(const char *control, int delta, const Mark &input, const std::string &view)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddNumberToObject(payload, "delta", delta);
    add_view(payload, view);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string adjust_payload(const char *control, const char *what, double amount, const std::string &range,
                           const std::string &subject, const Mark &input, const std::string &view)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddNumberToObject(payload, what, amount);
    cJSON_AddStringToObject(payload, "range", range.c_str());
    if (!subject.empty()) {
        cJSON_AddStringToObject(payload, "subject", subject.c_str());
    }
    add_view(payload, view);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string press_payload(const char *control, bool held, const std::string &subject, const Mark &input, const std::string &view, bool read)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddBoolToObject(payload, "long", held);
    if (!subject.empty()) {
        cJSON_AddStringToObject(payload, "subject", subject.c_str());
    }
    add_view(payload, view);
    add_read(payload, read);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string gesture_payload(const char *control, const char *gesture, const Touched &on, const Mark &input, const std::string &view, bool read)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddStringToObject(payload, "gesture", gesture);
    const std::pair<const char *, const std::string &> said[] = {
        {"target", on.target}, {"item", on.item}, {"hit", on.hit}, {"subject", on.subject}};
    for (const auto &[name, id] : said) {
        if (!id.empty()) {
            cJSON_AddStringToObject(payload, name, id.c_str());
        }
    }
    add_view(payload, view);
    add_read(payload, read);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string drag_payload(const char *control, const std::string &range, double share, const Mark &input, const std::string &view)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddStringToObject(payload, "gesture", "drag");
    cJSON_AddStringToObject(payload, "range", range.c_str());
    cJSON_AddNumberToObject(payload, "value", share);
    add_view(payload, view);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::optional<Capabilities> capabilities_from_board(const char *json, size_t len, const std::string &device_id,
                                                    const std::string &trusts)
{
    Json root(parse(json, len));
    const cJSON *components = cJSON_GetObjectItemCaseSensitive(root.root, "components");
    const cJSON *surfaces = cJSON_GetObjectItemCaseSensitive(root.root, "surfaces");
    if (!cJSON_IsArray(components) || !cJSON_IsArray(surfaces)) {
        return std::nullopt;
    }
    Json metadata(cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(root.root, "metadata"), true));
    if (!cJSON_IsObject(metadata.root)) {
        cJSON_Delete(metadata.root);
        metadata.root = cJSON_CreateObject();
    }
    cJSON_DeleteItemFromObjectCaseSensitive(metadata.root, "device_id");
    cJSON_AddStringToObject(metadata.root, "device_id", device_id.c_str());
    cJSON_DeleteItemFromObjectCaseSensitive(metadata.root, "trusts");
    if (!trusts.empty()) {
        cJSON_AddStringToObject(metadata.root, "trusts", trusts.c_str());
    }
    const bool follows = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(metadata.root, "follows")) > 0;
    std::vector<std::string> means;
    std::vector<Adjuster> adjusts;
    std::vector<std::string> selects, backs, back_gestures, named;
    const cJSON *component = nullptr;
    cJSON_ArrayForEach(component, components) {
        const cJSON *input = cJSON_GetObjectItemCaseSensitive(component, "input");
        const std::string kind = text_of(input, "kind");
        if (!text_of(input, "means").empty()) {
            means.push_back(text_of(component, "id"));
        } else if (text_of(input, "role") == "adjust" && (kind == "relative" || kind == "absolute")) {
            adjusts.push_back({text_of(component, "id"), kind == "absolute"});
        } else if (text_of(input, "role") == "select" && kind == "press") {
            selects.push_back(text_of(component, "id"));
        } else if (text_of(input, "role") == "back" && kind == "press") {
            backs.push_back(text_of(component, "id"));
        } else if (kind == "press" && text_of(input, "role").empty() && cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(input, "printed"))) {
            named.push_back(text_of(component, "id"));
        } else if (kind == "gesture" && text_of(component, "id") == "screen_touch") {
            const cJSON *gesture = nullptr;
            cJSON_ArrayForEach(gesture, cJSON_GetObjectItemCaseSensitive(input, "gestures")) {
                if (gesture->string && cJSON_IsString(gesture) && std::strcmp(gesture->valuestring, "back") == 0) {
                    back_gestures.push_back(gesture->string);
                }
            }
        }
    }
    bool shows = false, has_screen = false;
    const cJSON *surface = nullptr;
    cJSON_ArrayForEach(surface, surfaces) {
        const std::string role = text_of(surface, "role");
        shows = shows || role == "sign";
        has_screen = has_screen || role == "main_display";
    }
    return Capabilities{wrap("components", components), wrap("surfaces", surfaces), print(metadata.root),
                        cJSON_GetArraySize(surfaces) == 0, std::move(means), std::move(adjusts), std::move(selects),
                        std::move(backs), std::move(back_gestures), shows && !has_screen, follows, std::move(named)};
}

// Its levels are those of our own text, and cJSON reads no deeper than its limit
static void lay_into(cJSON *to, const cJSON *more)
{
    const cJSON *one = nullptr;
    cJSON_ArrayForEach(one, more) {
        cJSON *there = cJSON_GetObjectItemCaseSensitive(to, one->string);
        if (cJSON_IsObject(there) && cJSON_IsObject(one)) {
            lay_into(there, one);
        } else {
            cJSON_DeleteItemFromObjectCaseSensitive(to, one->string);
            cJSON_AddItemToObject(to, one->string, cJSON_Duplicate(one, true));
        }
    }
}

static bool lay_into_named(std::string &board, const char *kind, const cJSON *more)
{
    if (!cJSON_IsObject(more)) {
        return !more;
    }
    Json root(parse(board.c_str(), board.size()));
    const cJSON *all = cJSON_GetObjectItemCaseSensitive(root.root, kind);
    const cJSON *one = nullptr;
    cJSON_ArrayForEach(one, more) {
        cJSON *found = nullptr, *there = nullptr;
        cJSON_ArrayForEach(there, all) {
            found = text_of(there, "id") == one->string ? there : found;
        }
        if (!found || !cJSON_IsObject(one)) {
            return false;
        }
        lay_into(found, one);
    }
    board = print(root.root);
    return true;
}

std::optional<Capabilities> with_program(const Capabilities &board, const std::string &json)
{
    Json more(parse(json.c_str(), json.size()));
    Capabilities out = board;
    const bool fits = cJSON_IsObject(more.root) &&
                      lay_into_named(out.components, "components", cJSON_GetObjectItemCaseSensitive(more.root, "components")) &&
                      lay_into_named(out.surfaces, "surfaces", cJSON_GetObjectItemCaseSensitive(more.root, "surfaces"));
    return fits ? std::optional(std::move(out)) : std::nullopt;
}

} // namespace xlinx
