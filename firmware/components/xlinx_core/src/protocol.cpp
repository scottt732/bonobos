// sdks/esp-idf/xlinx/xlinx_core/src/protocol.cpp
#include "xlinx/protocol.hpp"

#include <algorithm>
#include <cmath>
#include <set>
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

std::vector<PanelEntry> entries_of(const cJSON *scene)
{
    std::vector<PanelEntry> entries;
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, list_of(scene, "entries")) {
        PanelEntry e{text_of(entry, "id"), text_of(entry, "label"), on_of(entry), bool_of(entry, "enabled")};
        e.icon = text_of(entry, "icon");
        e.icon_alone = bool_of(entry, "icon_alone");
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
        r.items.push_back({text_of(item, "id"), text_of(item, "label"), item_state_of(item)});
    }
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

Panel panel_of(const cJSON *scene)
{
    Panel p;
    p.title = text_of(scene, "title");
    p.text = text_of(scene, "text");
    p.image = text_of(scene, "image");
    p.entries = entries_of(scene);
    p.selected_index = p.entries.empty() ? -1 : int_of(scene, "selected_index", -1);
    p.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    p.app_away = bool_of(scene, "app_away");
    return p;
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
    v.min = number_of(scene, "min", 0);
    v.max = number_of(scene, "max", 0);
    v.step = number_of(scene, "step", 1);
    if (v.max < v.min || v.step <= 0) {
        return std::nullopt;
    }
    v.fast_step = std::max(v.step, number_of(scene, "fast_step", v.step));
    v.value = std::clamp(number_of(scene, "value", v.min), v.min, v.max);
    v.unit = text_of(scene, "unit");
    v.ack = mark_of(cJSON_GetObjectItemCaseSensitive(scene, "ack"));
    v.app_away = bool_of(scene, "app_away");
    v.entries = entries_of(scene);
    return v;
}

std::optional<Notice> notice_of(const cJSON *scene)
{
    const cJSON *notice = cJSON_GetObjectItemCaseSensitive(scene, "notice");
    Notice n{text_of(notice, "id"), text_of(notice, "text"), bool_of(notice, "ok"), text_of(notice, "opens")};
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

std::optional<DeviceState> parse_device_state(const char *json, size_t len)
{
    if (!json || len == 0) {
        return std::nullopt;
    }
    Json root(parse(json, len));
    if (!cJSON_IsObject(root.root)) {
        return std::nullopt;
    }
    DeviceState state;
    state.scene_id = text_of(root.root, "scene_id");
    state.depth = int_of(root.root, "scene_stack_depth", 0);
    const cJSON *scene = cJSON_GetObjectItemCaseSensitive(root.root, "scene");
    if (cJSON_IsObject(scene)) {
        state.scene_type = text_of(scene, "type");
        if (state.scene_type == "gallery") {
            state.gallery = gallery_of(scene);
        } else if (state.scene_type == "list" && cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(scene, "items"))) {
            state.rows = rows_of(scene);
        } else if (state.scene_type == "panel") {
            state.panel = panel_of(scene);
        } else if (state.scene_type == "value") {
            state.value = value_of(scene);
        }
        const bool known = state.scene_type == "gallery" || state.scene_type == "list" || state.scene_type == "panel" ||
                           state.scene_type == "value";
        state.unreadable = known && !state.drawable();
        if (state.scene_id == "binding" && !known) {
            state.bound_app_id = text_of(scene, "bound_app_id");
            state.controls = texts_of(scene, "controls");
        }
        state.of = text_of(scene, "of");
        state.subject = text_of(scene, "subject");
        state.notice = notice_of(scene);
        state.waiting = waiting_of(scene);
        state.menu = menu_of(scene);
    } else {
        state.unreadable = true;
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

std::string turn_payload(const char *control, int delta, const Mark &input)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddNumberToObject(payload, "delta", delta);
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string press_payload(const char *control, bool held, const std::string &subject, const Mark &input)
{
    Json root(cJSON_CreateObject());
    cJSON_AddStringToObject(root.root, "control", control);
    cJSON *payload = cJSON_AddObjectToObject(root.root, "payload");
    cJSON_AddBoolToObject(payload, "long", held);
    if (!subject.empty()) {
        cJSON_AddStringToObject(payload, "subject", subject.c_str());
    }
    cJSON_AddItemToObject(root.root, "input", input_object(input));
    return print(root.root);
}

std::string gesture_payload(const char *control, const char *gesture, const Touched &on, const Mark &input)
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
    std::vector<std::string> means;
    const cJSON *component = nullptr;
    cJSON_ArrayForEach(component, components) {
        if (!text_of(cJSON_GetObjectItemCaseSensitive(component, "input"), "means").empty()) {
            means.push_back(text_of(component, "id"));
        }
    }
    return Capabilities{wrap("components", components), wrap("surfaces", surfaces), print(metadata.root),
                        cJSON_GetArraySize(surfaces) == 0, std::move(means)};
}

} // namespace xlinx
