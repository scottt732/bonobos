// sdks/esp-idf/xlinx/xlinx_core/test/test_protocol.cpp
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "cJSON.h"
#include "xlinx/protocol.hpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace xlinx;

static std::string read(const std::string &path)
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    if (text.str().empty()) {
        std::fprintf(stderr, "missing %s\n", path.c_str());
        ++failures;
    }
    return text.str();
}

static std::string example(const char *name) { return read(std::string(XLINX_EXAMPLES) + "/" + name); }

static bool same_json(const std::string &a, const std::string &b)
{
    cJSON *x = cJSON_Parse(a.c_str()), *y = cJSON_Parse(b.c_str());
    const bool same = x && y && cJSON_Compare(x, y, true);
    cJSON_Delete(x);
    cJSON_Delete(y);
    return same;
}

static void topics()
{
    const Topics t{"xlinx", "knob-3f2a"};
    CHECK(t.availability() == "xlinx/devices/knob-3f2a/v1/availability");
    CHECK(t.capability("surfaces") == "xlinx/devices/knob-3f2a/v1/capabilities/surfaces");
    CHECK(t.input() == "xlinx/devices/knob-3f2a/v1/input");
    CHECK(t.state() == "xlinx/endpoints/device:knob-3f2a/v1/state");
}

static void gallery_state()
{
    const std::string state = "{\"scene_stack_depth\":1,\"scene_id\":\"gallery:grid\",\"scene\":" +
                              example("gallery-scene.knob.json") + "}";
    auto parsed = parse_device_state(state.data(), state.size());
    CHECK(parsed && parsed->gallery);
    if (!parsed || !parsed->gallery) {
        return;
    }
    const Gallery &g = *parsed->gallery;
    CHECK(parsed->depth == 1 && parsed->scene_id == "gallery:grid");
    CHECK(parsed->scene_type == "gallery");
    CHECK(g.affordance == "grid");
    CHECK(g.items.size() == 5);
    CHECK(g.items[0].id == "e0" && g.items[0].label == "Zero");
    CHECK(g.items[0].image.rfind("http://", 0) == 0);
    CHECK(g.items[4].image.empty());                        // "image": null
    CHECK(g.items[2].preview.width == 1600 && g.items[2].preview.height == 900 && g.items[2].preview.blurhash.empty());
    CHECK(g.items[4].preview.width == 0);
    CHECK(g.selected_index == 3 && g.window_start == 0 && g.total == 240 && g.more);
    CHECK(g.ack && g.ack->boot == "9c41e0" && g.ack->n == 118);
    CHECK(!g.app_away);
    CHECK(g.last_index() == 239);
}

// A newer engine may add fields to a gallery, and a board may name hints this SDK doesn't know
static void newer_messages()
{
    std::string scene = example("gallery-scene.knob.json");
    scene.insert(scene.find('{') + 1, R"("loading":true,"targets":[{"id":"details","label":"More"}],"notice":{"id":"1"},)");
    const std::string state = "{\"scene_stack_depth\":1,\"scene_id\":\"gallery:grid\",\"scene\":" + scene + "}";
    auto parsed = parse_device_state(state.data(), state.size());
    CHECK(parsed && parsed->gallery && parsed->gallery->items.size() == 5);
    CHECK(parsed && parsed->gallery && parsed->gallery->selected_index == 3);
    CHECK(parsed && parsed->gallery && parsed->gallery->loading && !parsed->notice);

    const std::string hints = example("device-components.hints.json");
    std::string board = hints;
    board.insert(board.find('{') + 1, R"("surfaces":[],)");
    auto caps = capabilities_from_board(board.data(), board.size(), "knob-3f2a");
    CHECK(caps && same_json(caps->components, hints));      // passed on as written, null hints too
}

static void a_program_says_what_it_draws()
{
    const std::string board = R"({"components":[{"id":"dial","type":"encoder"},{"id":"screen_touch","type":"touch","input":{"kind":"gesture","gestures":{"tap":"select"}}}],
        "surfaces":[{"id":"screen","role":"main_display","width":466,"scene_types":{"list":{"window":41},"value":{}}}]})";
    const auto caps = capabilities_from_board(board.data(), board.size(), "knob-3f2a");
    CHECK(caps);
    const auto more = with_program(*caps, R"({"components":{"screen_touch":{"input":{"gestures":{"drag":"adjust"}}}},
        "surfaces":{"screen":{"arxenal":12,"components":{"fader":{}},"scene_types":{"list":{"window":21},"panel":{"values":true}}}}})");
    CHECK(more && same_json(more->components, R"({"components":[{"id":"dial","type":"encoder"},{"id":"screen_touch","type":"touch",
        "input":{"kind":"gesture","gestures":{"tap":"select","drag":"adjust"}}}]})"));
    CHECK(more && same_json(more->surfaces, R"({"surfaces":[{"id":"screen","role":"main_display","width":466,"arxenal":12,"components":{"fader":{}},
        "scene_types":{"list":{"window":21},"value":{},"panel":{"values":true}}}]})"));
    CHECK(more && more->metadata == caps->metadata);
    const auto same = with_program(*caps, "{}");
    CHECK(same && same->surfaces == caps->surfaces && same->components == caps->components);
    for (const char *bad : {"", "[]", "{nope", R"({"surfaces":{"other":{}}})", R"({"surfaces":{"screen":3}})", R"({"components":["dial"]})"}) {
        CHECK(!with_program(*caps, bad));
    }
}

static void binding_state_and_bad_text()
{
    const std::string base =
        R"({"scene_stack_depth":1,"scene_id":"binding","scene":{"bound_app_id":"demo_menu","context_id":"default"}})";
    auto parsed = parse_device_state(base.data(), base.size());
    CHECK(parsed && !parsed->gallery && parsed->bound_app_id == "demo_menu");
    const std::string pushed = R"({"scene_stack_depth":2,"scene_id":"menu","scene":{"type":"list"}})";
    parsed = parse_device_state(pushed.data(), pushed.size());
    CHECK(parsed && parsed->depth == 2 && !parsed->gallery);
    CHECK(parsed && parsed->scene_type == "list");          // API 3 reports the type of any scene
    CHECK(!parse_device_state("", 0));
    CHECK(!parse_device_state("{nope", 5));
    const auto state = [](const std::string &json) { return parse_device_state(json.data(), json.size()); };
    CHECK(state("{} \r\n\t") && !state("{} {}") && !state("{}x"));
    const auto ack = [&](const char *n) {
        return state(std::string(R"({"scene":{"type":"gallery","items":[],"ack":{"boot":"b","n":)") + n + "}}}")->gallery->ack;
    };
    CHECK(ack("7")->n == 7 && ack("4294967295")->n == UINT32_MAX);
    CHECK(ack("4294967296")->n == UINT32_MAX);
    CHECK(!ack("9007199254740992") && !ack("1e300") && !ack("1.5") && !ack("-1") && !ack("null"));
    CHECK(state(R"({"scene":{"type":"gallery","items":{"a":{"id":"x"}}}})")->gallery->items.empty());
    const std::string no_total =
        R"({"scene_stack_depth":1,"scene_id":"gallery:g","scene":{"type":"gallery","affordance":"g","items":[{"id":"a","label":"A","image":null}],"selected_index":0,"window_start":4,"total":null,"more":false,"ack":null,"app_away":true}})";
    parsed = parse_device_state(no_total.data(), no_total.size());
    CHECK(parsed && parsed->gallery && parsed->gallery->total == -1 && !parsed->gallery->ack);
    CHECK(parsed && parsed->gallery && parsed->gallery->app_away && parsed->gallery->last_index() == 4);
}

static std::optional<DeviceState> state_with(const std::string &scene)
{
    const std::string state = "{\"scene_stack_depth\":1,\"scene_id\":\"x\",\"scene\":" + scene + "}";
    return parse_device_state(state.data(), state.size());
}

static void a_value_in_another_unit()
{
    const auto with = [](const std::string &max, const std::string &other) {
        const auto s = state_with(R"({"type":"value","affordance":"a","label":"A","min":-40,"step":0.5,"value":21.5,"max":)" + max + R"(,"other_unit":)" + other + "}");
        return s && s->value ? s->value->other_unit : std::nullopt;
    };
    const std::string f = R"({"unit":"°F","times":1.8,"plus":32,"decimals":1})";
    const auto other = with("30", f);
    CHECK(other && other->words(21.5) == "70.7 °F" && other->words(-40) == "-40.0 °F" && other->words(-17.79) == "0.0 °F");
    CHECK(with("1e9", f) && with("1e9", f)->words(1e9) == "1800000032.0 °F");
    CHECK(!with("2e9", f) && !with("1e308", f) && !with("30", R"({"unit":"°F","times":1e308,"plus":32,"decimals":1})"));
    CHECK(!with("30", R"({"unit":"°F","times":0,"plus":32,"decimals":1})") && !with("30", R"({"unit":"°F","times":1.8,"plus":32,"decimals":5})"));
}

static void panel_list_and_value()
{
    auto s = state_with(example("panel-scene.element.json"));
    CHECK(s && s->drawable() && s->panel && !s->notice);
    if (s && s->panel) {
        const Panel &p = *s->panel;
        CHECK(p.title == "Three" && p.text == "A chair by the window" && p.image.rfind("http://", 0) == 0);
        CHECK(p.entries.size() == 2 && p.entries[0].id == "save" && p.entries[0].enabled && !p.entries[0].on);
        CHECK(p.entries.size() == 2 && p.entries[1].on && !*p.entries[1].on);
        CHECK(p.entries.size() == 2 && p.entries[0].icon == "bookmark-simple" && !p.entries[0].icon_alone);
        CHECK(p.selected_index == -1 && p.ack && p.ack->n == 131);
    }
    CHECK(s && s->keys.empty());
    s = state_with(example("gallery-scene.keys.json"));
    CHECK(s && s->gallery && s->gallery->entries.empty() && s->keys.size() == 4);
    if (s && s->keys.size() == 4) {
        CHECK(s->keys[0].id == "all" && s->keys[0].on == true && s->keys[2].icon == "heart" && !s->keys[3].enabled);
    }
    s = state_with(example("list-scene.chooser.json"));
    CHECK(s && s->rows && s->notice);
    if (s && s->rows && s->notice) {
        CHECK(s->rows->prompt == "Save" && s->rows->items.size() == 2 && s->rows->items[1].label == "Bathrooms");
        CHECK(s->rows->selected_index == 1 && s->rows->last_index() == 1 && !s->rows->loading);
        CHECK(s->notice->text == "Saved to Bathrooms" && s->notice->ok);
    }
    s = state_with(example("value-scene.position.json"));
    CHECK(s && s->value);
    if (s && s->value) {
        CHECK(s->value->value == 65 && s->value->max == 600 && s->value->step == 5 && s->value->unit == "s");
        CHECK(s->value->image.empty());
    }
}

static void damaged_scenes()
{
    // Nothing here may crash, nor show a number that isn't one
    for (const char *scene : {R"({"type":"value"})", R"({"type":"value","min":9,"max":1,"step":1,"value":5})",
                              R"({"type":"value","min":0,"max":10,"step":0,"value":5})", R"({"type":"list"})",
                              R"({"type":"list","items":7})"}) {
        auto s = state_with(scene);
        CHECK(s && (!s->value || s->value->step > 0) && !s->rows);
    }
    auto s = state_with(R"({"type":"value","min":0,"max":10,"step":1,"value":"high"})");
    CHECK(s && s->value && s->value->value == 0);
    s = state_with(R"({"type":"value","min":0,"max":10,"step":1,"value":1e300})");
    CHECK(s && s->value && s->value->value == 10);
    s = state_with(R"({"type":"list","items":[3,{"id":4}],"selected_index":1e300,"total":null})");
    CHECK(s && s->rows && s->rows->items.size() == 2 && s->rows->last_index() == 1);
    s = state_with(R"({"type":"panel","entries":[],"selected_index":0,"notice":{"id":"1"}})");
    CHECK(s && s->panel && s->panel->selected_index == -1 && !s->notice);
    CHECK(s && !s->waiting);
    s = state_with(R"({"type":"panel","entries":[],"notice":{"id":"1","text":"Hi","ok":true,"opens":"@messages"},"waiting":{"count":2,"urgent":true,"opens":"@messages"}})");
    CHECK(s && s->notice && s->notice->opens == "@messages");
    CHECK(s && s->waiting && s->waiting->count == 2 && s->waiting->urgent && s->waiting->opens == "@messages");
    for (const char *scene : {R"({"type":"panel","entries":[],"waiting":7})", R"({"type":"panel","entries":[],"waiting":{"count":"many"}})",
                              R"({"type":"panel","entries":[],"waiting":{"count":-1}})"}) {
        s = state_with(scene);
        CHECK(s && s->panel && !s->waiting);
    }
    s = state_with(R"({"type":"panel","entries":"none"})");
    CHECK(s && s->panel && s->panel->entries.empty());
}

static void inputs()
{
    CHECK(same_json(turn_payload("dial", 5, Mark{"9c41e0", 118}, "v1"), example("device-input.turn.json")));
    CHECK(same_json(gesture_payload("screen_touch", "swipe_right", {}, Mark{"9c41e0", 120}, "v1"),
                    example("device-input.gesture.json")));
    CHECK(same_json(gesture_payload("screen_touch", "tap", {.target = "save"}, Mark{"9c41e0", 133}),
                    example("device-input.tap-target.json")));
    CHECK(gesture_payload("screen_touch", "tap", {.item = "a", .hit = "b", .subject = "a"}, Mark{"9c41e0", 7}) ==
          R"({"control":"screen_touch","payload":{"gesture":"tap","item":"a","hit":"b","subject":"a"},"input":{"boot":"9c41e0","n":7}})");
    CHECK(press_payload("press", true, "a", Mark{"9c41e0", 8}) ==
          R"({"control":"press","payload":{"long":true,"subject":"a"},"input":{"boot":"9c41e0","n":8}})");
}

static void capabilities()
{
    const std::string board = read(XLINX_BOARD);
    auto caps = capabilities_from_board(board.data(), board.size(), "knob-3f2a");
    CHECK(caps.has_value());
    if (!caps) {
        return;
    }
    cJSON *components = cJSON_Parse(caps->components.c_str());
    cJSON *surfaces = cJSON_Parse(caps->surfaces.c_str());
    cJSON *metadata = cJSON_Parse(caps->metadata.c_str());
    CHECK(cJSON_GetArraySize(cJSON_GetObjectItem(components, "components")) == 2);
    CHECK(cJSON_GetArraySize(cJSON_GetObjectItem(surfaces, "surfaces")) == 1);
    CHECK(std::string(cJSON_GetStringValue(cJSON_GetObjectItem(metadata, "device_id"))) == "knob-3f2a");
    cJSON_Delete(components);
    cJSON_Delete(surfaces);
    CHECK(!cJSON_GetObjectItem(metadata, "trusts"));
    cJSON_Delete(metadata);
    auto trusting = capabilities_from_board(board.data(), board.size(), "knob-3f2a", "4d5e");
    CHECK(trusting && trusting->metadata.find("\"trusts\":\"4d5e\"") != std::string::npos);
    CHECK(!capabilities_from_board("{\"components\":[]}", 17, "x"));   // no surfaces
}

// A board that has room for them gets the first entries of the panel beside the other scenes
static void entries_beside_a_scene()
{
    const std::string entries = R"("entries":[{"id":"like","label":"Like","on":true,"enabled":true,"icon":"heart"},)"
                                R"({"id":"@apps","label":"Switch to","enabled":false}]})";
    const auto are_there = [](const std::vector<PanelEntry> &e) {
        return e.size() == 2 && e[0].id == "like" && e[0].label == "Like" && e[0].on == true && e[0].enabled && e[0].icon == "heart" &&
               e[1].id == "@apps" && !e[1].on && !e[1].enabled && e[1].icon.empty();
    };
    auto s = state_with(R"({"type":"gallery","items":[],)" + entries);
    CHECK(s && s->gallery && are_there(s->gallery->entries));
    s = state_with(R"({"type":"list","items":[],)" + entries);
    CHECK(s && s->rows && are_there(s->rows->entries));
    s = state_with(R"({"type":"value","min":0,"max":1,"step":1,)" + entries);
    CHECK(s && s->value && are_there(s->value->entries));
    s = state_with(R"({"type":"value","min":0,"max":1,"step":1,"entries":7})");
    CHECK(s && s->value && s->value->entries.empty());
}

// All of a choice's options, or none: a part of them would say that there is nothing else
static void options_of_a_choice()
{
    auto s = state_with(example("panel-scene.choices.json"));
    CHECK(s && s->panel && s->panel->entries.size() == 3 && s->panel->together.empty());
    if (s && s->panel && s->panel->entries.size() == 3) {
        const std::vector<Option> &room = s->panel->entries[0].options;
        CHECK(room.size() == 2 && room[1].id == "room:hall" && room[1].label == "Hall" && room[1].on && !room[0].on);
        CHECK(s->panel->entries[1].options.size() == 3 && s->panel->entries[2].options.empty());
    }
    const auto count = [](const std::string &options) {
        const auto one = state_with(R"({"type":"panel","entries":[{"id":"a","label":"A","options":)" + options + "}]}");
        return one && one->panel && one->panel->entries.size() == 1 ? static_cast<int>(one->panel->entries[0].options.size()) : -1;
    };
    const auto many = [](int number) {
        std::string all;
        for (int i = 0; i < number; ++i) {
            all += std::string(i ? "," : "[") + R"({"id":"a:)" + std::to_string(i) + R"(","label":"x"})";
        }
        return all + "]";
    };
    CHECK(count(many(32)) == 32 && count(many(33)) == 0);
    CHECK(count("7") == 0 && count(R"([{"id":"a:1","label":"1"},{"label":"2"}])") == 0 && count("[3]") == 0);
}

int main()
{
    options_of_a_choice();
    topics();
    gallery_state();
    newer_messages();
    a_program_says_what_it_draws();
    binding_state_and_bad_text();
    panel_list_and_value();
    a_value_in_another_unit();
    entries_beside_a_scene();
    damaged_scenes();
    inputs();
    capabilities();
    if (failures) {
        return 1;
    }
    std::puts("protocol: ok");
    return 0;
}
