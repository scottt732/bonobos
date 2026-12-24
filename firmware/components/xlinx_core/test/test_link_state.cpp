// sdks/esp-idf/xlinx/xlinx_core/test/test_link_state.cpp
#include <cstdio>
#include <string>
#include "xlinx/link_state.hpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace xlinx;

static LinkState make()
{
    return LinkState(LinkConfig{"xlinx", "knob-3f2a", "9c41e0", Capabilities{"{\"components\":[]}", "{\"surfaces\":[]}", "{}"}});
}

static const std::string STATE = "xlinx/endpoints/device:knob-3f2a/v1/state";

static std::string gallery(int selected, int ack_n, const char *boot = "9c41e0")
{
    return "{\"scene_stack_depth\":1,\"scene_id\":\"gallery:grid\",\"scene\":{\"type\":\"gallery\",\"affordance\":\"grid\","
           "\"items\":[{\"id\":\"a\",\"label\":\"A\",\"image\":null},{\"id\":\"b\",\"label\":\"B\",\"image\":null}],"
           "\"selected_index\":" + std::to_string(selected) + ",\"window_start\":0,\"total\":20,\"more\":true,"
           "\"ack\":{\"boot\":\"" + boot + "\",\"n\":" + std::to_string(ack_n) + "},\"app_away\":false}}";
}

static void connect_announces_and_subscribes()
{
    LinkState link = make();
    CHECK(link.will().topic == "xlinx/devices/knob-3f2a/v1/availability" && link.will().payload == "offline" && link.will().retain);
    auto out = link.on_connected();
    CHECK(out.size() == 4);
    CHECK(out[0].payload == "online" && out[0].retain);
    CHECK(out[1].topic == "xlinx/devices/knob-3f2a/v1/capabilities/components" && out[1].retain && out[1].qos == 1);
    CHECK(out[2].topic.ends_with("/capabilities/surfaces") && out[3].topic.ends_with("/capabilities/metadata"));
    CHECK(link.subscriptions() == std::vector<std::string>{STATE});
    CHECK(link.view(0).connected);
}

static void turns_merge_count_and_move_ahead()
{
    LinkState link = make();
    link.on_connected();
    const std::string g = gallery(3, 0);
    CHECK(link.on_message(STATE, g.data(), g.size()));
    const uint32_t before = link.view(0).version;
    link.turn(1, 0);
    link.turn(1, 10);
    CHECK(link.view(10).shown == 5);        // ahead of the app, before sending
    CHECK(link.view(10).version != before);
    CHECK(link.tick(20).empty());           // still merging
    auto out = link.tick(40);
    CHECK(out.size() == 1);
    CHECK(out[0].topic == "xlinx/devices/knob-3f2a/v1/input" && !out[0].retain && out[0].qos == 0);
    CHECK(out[0].payload == R"({"control":"dial","payload":{"delta":2},"input":{"boot":"9c41e0","n":1}})");
    const std::string applied = gallery(5, 1);
    link.on_message(STATE, applied.data(), applied.size());
    CHECK(link.view(50).shown == 5);        // acknowledged: no double count
}

static std::string volume(const char *of, double value)
{
    return std::string("{\"scene\":{\"type\":\"value\",\"affordance\":\"volume\",\"title\":\"Volume\",\"image\":null,\"of\":\"") + of +
           "\",\"value\":" + std::to_string(value) + ",\"min\":0,\"max\":100,\"step\":1,\"unit\":\"%\",\"ack\":null,\"app_away\":false}}";
}

static void the_same_control_of_another_app_is_another_scene()
{
    LinkState link = make();
    link.on_connected();
    std::string s = volume("browser/tab-1", 50);
    link.on_message(STATE, s.data(), s.size());
    link.turn(1, 0);
    CHECK(link.tick(40).size() == 1);
    link.turn(4, 50);                       // not sent yet
    CHECK(link.view(50).value == 55);
    s = volume("browser/tab-1", 50);        // the same scene again: both stay
    link.on_message(STATE, s.data(), s.size());
    CHECK(link.view(55).value == 55);
    s = volume("home/living-room", 20);
    link.on_message(STATE, s.data(), s.size());
    CHECK(link.view(60).value == 20);       // no turn was meant for this one
    CHECK(link.tick(200).empty());          // and none reaches it
    link.turn(1, 300);
    CHECK(link.view(300).value == 21);
    CHECK(link.tick(340).size() == 1);
}

static void gestures_take_the_next_number()
{
    LinkState link = make();
    link.on_connected();
    link.turn(-1, 0);
    link.gesture("tap", "", 5);
    auto out = link.tick(40);
    CHECK(out.size() == 2);
    CHECK(out[0].payload.find("\"n\":1") != std::string::npos);
    CHECK(out[1].payload == R"({"control":"screen_touch","payload":{"gesture":"tap"},"input":{"boot":"9c41e0","n":2}})");
}

static void unacknowledged_turns_expire_and_nothing_goes_out_offline()
{
    LinkState link = make();
    link.on_connected();
    const std::string g = gallery(3, 0);
    link.on_message(STATE, g.data(), g.size());
    link.turn(2, 0);
    link.tick(40);
    CHECK(link.view(500).shown == 5);
    CHECK(link.view(3040).shown == 3);      // the app never answered
    link.on_disconnected();
    link.turn(1, 2000);
    link.gesture("tap", "", 2000);
    CHECK(link.tick(3000).empty());
    CHECK(!link.view(3000).connected);
}

static void other_topics_and_empty_state()
{
    LinkState link = make();
    CHECK(!link.on_message("xlinx/other", "{}", 2));
    const std::string g = gallery(1, 0);
    link.on_message(STATE, g.data(), g.size());
    CHECK(link.on_message(STATE, "", 0));   // retained state cleared
    CHECK(!link.view(0).state.gallery && link.view(0).shown == -1);
}

static void version_reads_without_a_copy()
{
    LinkState link = make();
    link.on_connected();
    const std::string g = gallery(3, 0);
    link.on_message(STATE, g.data(), g.size());
    const uint32_t v = link.version(0);
    CHECK(link.version(0) == v);            // nothing changed
    CHECK(link.view(0).version == v);       // the same number view() gives
    link.turn(1, 0);
    const uint32_t turned = link.version(10);
    CHECK(turned != v);                     // a local turn changes what is shown
    link.tick(40);
    CHECK(link.version(500) == turned);
    CHECK(link.version(3100) != turned);    // the unacknowledged turn expired
    CHECK(link.view(3100).shown == 3);
}

static void an_unknown_scene_type_shows_nothing_and_keeps_input_working()
{
    LinkState link = make();
    link.on_connected();
    const std::string g = gallery(3, 0);
    link.on_message(STATE, g.data(), g.size());
    const std::string unknown =
        R"({"scene_stack_depth":1,"scene_id":"hologram:x","scene":{"type":"hologram","selected_index":7}})";
    CHECK(link.on_message(STATE, unknown.data(), unknown.size()));
    CHECK(link.view(0).shown == -1 && link.view(0).state.scene_type == "hologram");
    link.gesture("swipe_right", "", 10);
    CHECK(link.tick(20).size() == 1);       // the person can still go back
}

static std::string rows(int selected, int ack_n)
{
    return R"({"scene_stack_depth":1,"scene_id":"list:c","scene":{"type":"list","affordance":"collections","prompt":"Save",)"
           R"("items":[{"id":"r0","label":"A"},{"id":"r1","label":"B"},{"id":"r2","label":"C"}],"selected_index":)" +
           std::to_string(selected) + R"(,"window_start":0,"total":3,"more":false,"loading":false,"ack":{"boot":"9c41e0","n":)" +
           std::to_string(ack_n) + R"(},"app_away":false}})";
}

static void send(LinkState &link, const std::string &state)
{
    link.on_message(STATE, state.data(), state.size());
}

static bool has(const Outgoing &out, const char *text) { return out.payload.find(text) != std::string::npos; }

static void a_tap_does_not_overtake_the_turn_before_it()
{
    LinkState link = make();
    link.on_connected();
    send(link, rows(0, 0));
    link.turn(1, 0);
    link.gesture("tap", "", 5);             // the turn is still waiting to be merged
    link.turn(1, 6);
    auto out = link.tick(10);
    CHECK(out.size() == 2);
    CHECK(out.size() == 2 && has(out[0], "\"delta\":1") && has(out[0], "\"n\":1"));
    CHECK(out.size() == 2 && has(out[1], "\"tap\"") && has(out[1], "\"n\":2"));
    out = link.tick(50);                    // and the turn after it follows
    CHECK(out.size() == 1 && has(out[0], "\"delta\":1") && has(out[0], "\"n\":3"));
    CHECK(link.view(50).shown == 2);
}

static void turns_for_the_scene_before_do_not_move_the_new_one()
{
    LinkState link = make();
    link.on_connected();
    send(link, gallery(3, 0));
    link.turn(2, 0);
    link.gesture("swipe_down", "", 5);
    link.turn(1, 10);                       // already meant for what the swipe opens
    link.tick(10);
    link.tick(60);
    CHECK(link.view(60).shown == 6);
    send(link, rows(0, 2));                 // the engine acknowledges the gesture that opened it
    CHECK(link.view(70).shown == 1);
    send(link, rows(1, 3));
    CHECK(link.view(80).shown == 1);
}

static void a_scene_the_page_opened_by_itself_starts_where_the_engine_says()
{
    LinkState link = make();
    link.on_connected();
    send(link, gallery(3, 0));
    link.gesture("tap", "", 0);
    link.tick(0);
    send(link, gallery(3, 1));              // the tap is dealt with
    link.turn(2, 10);
    link.tick(60);
    CHECK(link.view(60).shown == 5);
    send(link, rows(0, 1));
    CHECK(link.view(70).shown == 0);
    link.turn(1, 80);
    CHECK(link.view(80).shown == 1);
}

static void a_tap_is_for_the_picture_that_was_shown()
{
    LinkState link = make();
    link.on_connected();
    send(link, R"({"scene_stack_depth":1,"scene_id":"g","scene":{"type":"gallery","affordance":"photos","items":[)"
               R"({"id":"p2","label":"","image":null,"on":true},{"id":"p3","label":"","image":null,"on":false,"state":"aside"},)"
               R"({"id":"p4","label":"","image":null}],"selected_index":2,"window_start":2,"total":5,"more":false,)"
               R"("subject":"p2","ack":null}})");
    LinkState::View seen = link.view(0);
    CHECK(seen.state.gallery && seen.state.gallery->items[0].on == true && seen.state.gallery->items[1].state == "aside");
    CHECK(seen.marked_item() == "p2");
    link.turn(1, 0);
    seen = link.view(0);
    CHECK(seen.marked_item() == "p3");      // the one it shows, though the engine hasn't heard of the turn
    link.gesture("screen_touch", "tap", "", 5, seen.marked_item());
    const auto out = link.tick(5);
    CHECK(out.size() == 2 && has(out[1], R"("item":"p3","subject":"p2")"));
    link.turn(1, 100);
    CHECK(link.view(100).marked_item().empty());    // no mark that a tap could change
    link.turn(-9, 200);
    CHECK(link.view(200).marked_item().empty());    // not in the window
}

static void many_rows_and_damaged_text()
{
    LinkState link = make();
    link.on_connected();
    std::string items;
    for (int i = 0; i < 500; ++i) {
        items += (i ? "," : "") + (R"({"id":"r)" + std::to_string(i) + R"(","label":")") + std::string(i ? 3 : 300, 'x') +
                 (i == 1 ? "\xC3" : "") + "\"}";   // Row 1 ends inside a character
    }
    send(link, R"({"scene_stack_depth":1,"scene_id":"l","scene":{"type":"list","affordance":"a","items":[)" + items +
                   R"(],"selected_index":499,"window_start":0,"total":500,"more":false,"ack":null}})");
    const auto v = link.view(0);
    CHECK(v.state.rows && v.state.rows->items.size() == 500 && v.shown == 499);
    CHECK(v.state.rows && v.state.rows->items[0].label.size() == 300);
}

static void a_value_moves_in_steps_within_its_range()
{
    LinkState link = make();
    link.on_connected();
    send(link, R"({"scene_stack_depth":1,"scene_id":"v","scene":{"type":"value","affordance":"position","title":"T","image":null,)"
               R"("value":65,"min":0,"max":80,"step":5,"unit":"s","ack":null,"app_away":false}})");
    const uint32_t before = link.version(0);
    CHECK(link.view(0).value == 65 && link.view(0).shown == -1);
    link.turn(2, 0);
    CHECK(link.view(5).value == 75 && link.version(5) != before);
    link.turn(5, 6);
    CHECK(link.view(7).value == 80);
    CHECK(link.view(3100).value == 65);     // the page never answered
}

static void a_panel_highlights_only_if_the_engine_does()
{
    LinkState link = make();
    link.on_connected();
    const std::string head = R"({"scene_stack_depth":1,"scene_id":"p","scene":{"type":"panel","title":"","text":"","image":null,)"
                             R"("entries":[{"id":"a","label":"A","enabled":true},{"id":"b","label":"B","enabled":true}],"ack":null,)"
                             R"("app_away":false,"selected_index":)";
    send(link, head + "null}}");
    link.turn(1, 0);
    CHECK(link.view(1).shown == -1);        // the dial moves the page, not this
    link.gesture("tap", "b", 2);
    auto out = link.tick(3);
    CHECK(out.size() == 2 && has(out[1], R"("target":"b")"));
    send(link, head + "0}}");
    link.turn(5, 10);
    CHECK(link.view(11).shown == 1);
}

static void a_wide_range_goes_faster_when_turned_fast()
{
    const std::string head = R"({"scene_stack_depth":1,"scene_id":"v","scene":{"type":"value","affordance":"position","title":"T",)"
                             R"("image":null,"value":0,"min":0,"step":5,"unit":"s","ack":null,"app_away":false,"fast_step":145,"max":)";
    LinkState link = make();
    link.on_connected();
    send(link, head + "7200}}");            // two hours: 1440 steps
    uint32_t now = 1000;
    for (int i = 0; i < 4; ++i, now += 200) {
        link.turn(1, now);
    }
    CHECK(link.view(now - 200).value == 20);        // slowly: every step
    link.tick(now);
    now += 4000;
    for (int i = 0; i < 20; ++i, now += 25) {
        link.turn(1, now);
    }
    const double far = link.view(now).value;
    CHECK(far > 1200 && far <= 20 * 7200 / 50);
    link.turn(-1, now);
    CHECK(link.view(now).value == far - 5);         // back: carefully again
    double sent = 0;                                // what is shown is what is sent
    for (const Outgoing &o : link.tick(now + 100)) {
        sent += std::atoi(o.payload.c_str() + o.payload.find("\"delta\":") + 8);
    }
    CHECK(sent * 5 == far - 5);

    send(link, R"({"scene_stack_depth":1,"scene_id":"v","scene":{"type":"value","affordance":"position","title":"T","image":null,)"
               R"("value":0,"min":0,"max":100,"step":5,"unit":"s","ack":null,"app_away":false}})");    // the engine allows no more
    now += 4000;
    for (int i = 0; i < 6; ++i, now += 25) {
        link.turn(1, now);
    }
    CHECK(link.view(now).value == 30);
}

static void the_devices_menu()
{
    LinkState link = make();
    link.on_connected();
    const std::string head = R"({"scene_stack_depth":1,"scene_id":"g","scene":{"type":"gallery","affordance":"a","items":[],"ack":null)";
    send(link, head + "}}");
    CHECK(!link.view(0).state.menu);
    send(link, head + R"(,"menu":{"label":"Save","open":true,"ack":{"boot":"9c41e0","n":7}}}})");
    const auto menu = link.view(0).state.menu;
    CHECK(menu && menu->label == "Save" && menu->open && menu->ack && menu->ack->n == 7);
    CHECK(link.view(0).menu_input == 0);
    link.gesture("tap", "", 0);
    link.tick(0);
    CHECK(link.view(0).menu_input == 0);
    link.gesture("menu", "open", "", 0);
    const auto out = link.tick(1);
    CHECK(out.size() == 1 && has(out[0], R"("control":"menu")") && has(out[0], R"("gesture":"open")"));
    CHECK(link.view(1).menu_input == 2);
}

static void a_message_that_cannot_be_shown_says_so()
{
    LinkState link = make();
    link.on_connected();
    CHECK(!link.view(0).state.unreadable);  // nothing came yet
    const auto good = gallery(3, 0);
    for (const char *bad : {"{nope", "[]", R"({"scene":7})", R"({"scene":{"type":"value","min":9,"max":1}})",
                            R"({"scene":{"type":"list"}})"}) {
        send(link, good);
        CHECK(!link.view(0).state.unreadable && link.view(0).shown == 3);
        const uint32_t before = link.version(0);
        send(link, bad);
        CHECK(link.view(0).state.unreadable && !link.view(0).state.drawable() && link.view(0).shown == -1);
        CHECK(link.version(0) != before);
    }
    send(link, good);
    CHECK(link.on_message(STATE, nullptr, LinkState::MAX_MESSAGE + 1));     // too long to keep
    CHECK(link.view(0).state.unreadable && !link.view(0).state.drawable());
    send(link, good + std::string(LinkState::MAX_MESSAGE - good.size(), ' '));
    CHECK(!link.view(0).state.unreadable && link.view(0).shown == 3);
    send(link, "");
    CHECK(!link.view(0).state.unreadable && !link.view(0).state.drawable());
    send(link, R"({"scene":{"type":"hologram"}})");
    CHECK(!link.view(0).state.unreadable);
}

static void a_press_says_if_it_was_long()
{
    LinkState link = make();
    link.on_connected();
    link.turn(1, 0);
    link.press("press", false, 5);
    link.press("press", true, 900);
    const auto out = link.tick(900);
    CHECK(out.size() == 3 && has(out[0], "\"delta\":1"));
    CHECK(out.size() == 3 && out[1].payload == R"({"control":"press","payload":{"long":false},"input":{"boot":"9c41e0","n":2}})");
    CHECK(out.size() == 3 && has(out[2], R"("long":true)") && has(out[2], "\"n\":3"));
    CHECK(link.view(900).menu_input == 0);
    link.on_disconnected();
    link.press("press", false, 1000);
    CHECK(link.tick(1000).empty());
}

static void a_trouble_is_kept_until_it_is_over()
{
    LinkState link = make();
    CHECK(!link.view(0).trouble);
    link.on_trouble("login.refused");
    const auto view = link.view(0);
    CHECK(view.trouble && std::string(view.trouble->title) == "The broker refused the sign-in");
    link.on_trouble("login.refused");       // the next try
    link.on_disconnected();
    CHECK(link.version(0) == view.version);
    link.on_connected();
    CHECK(!link.view(0).trouble && link.version(0) != view.version);
    link.on_disconnected();
    link.on_trouble("lost.closed");
    CHECK(link.view(0).trouble);
}

int main()
{
    a_trouble_is_kept_until_it_is_over();
    a_message_that_cannot_be_shown_says_so();
    a_press_says_if_it_was_long();
    connect_announces_and_subscribes();
    turns_merge_count_and_move_ahead();
    the_same_control_of_another_app_is_another_scene();
    gestures_take_the_next_number();
    unacknowledged_turns_expire_and_nothing_goes_out_offline();
    other_topics_and_empty_state();
    an_unknown_scene_type_shows_nothing_and_keeps_input_working();
    version_reads_without_a_copy();
    a_tap_does_not_overtake_the_turn_before_it();
    turns_for_the_scene_before_do_not_move_the_new_one();
    a_scene_the_page_opened_by_itself_starts_where_the_engine_says();
    a_tap_is_for_the_picture_that_was_shown();
    many_rows_and_damaged_text();
    a_value_moves_in_steps_within_its_range();
    a_panel_highlights_only_if_the_engine_does();
    a_wide_range_goes_faster_when_turned_fast();
    the_devices_menu();
    if (failures) {
        return 1;
    }
    std::puts("link_state: ok");
    return 0;
}
