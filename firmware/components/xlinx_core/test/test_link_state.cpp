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
    CHECK(out.size() == 5);
    CHECK(out[4].topic == "xlinx/devices/knob-3f2a/v1/page" && out[4].payload.empty() && out[4].retain && out[4].qos == 1);
    CHECK(out[0].payload == "online" && out[0].retain);
    CHECK(out[1].topic == "xlinx/devices/knob-3f2a/v1/capabilities/components" && out[1].retain && out[1].qos == 1);
    CHECK(out[2].topic.ends_with("/capabilities/surfaces") && out[3].topic.ends_with("/capabilities/metadata"));
    CHECK(link.subscriptions() == std::vector<std::string>{STATE});
    CHECK(link.view(0).connected);
}

static void what_it_measures_goes_out_when_it_reads_differently()
{
    LinkState link = make();
    link.readings({{"outside", "Outside", "°C", -4.52, 1}, {"door", "Door", "", std::nullopt, 0}});
    CHECK(link.tick(0).empty());            // nobody to tell yet
    auto out = link.on_connected();
    CHECK(out[4].payload == R"({"v":1,"seq":1,"affordances":[{"id":"outside","kind":"reading","label":"Outside","state":{"value":"-4.5","unit":"°C"}},)"
                            R"({"id":"door","kind":"reading","label":"Door","state":{"value":null}}]})");
    CHECK(link.tick(10).empty());
    link.readings({{"outside", "Outside", "°C", -4.48, 1}, {"door", "Door", "", std::nullopt, 0}});
    CHECK(link.tick(20).empty());           // it reads the same
    link.readings({{"outside", "Outside", "°C", -0.04, 1}});
    out = link.tick(30);
    CHECK(out.size() == 1 && out[0].topic.ends_with("/page") && out[0].retain);
    CHECK(out[0].payload.find("\"value\":\"0.0\",") != std::string::npos && out[0].payload.find("\"seq\":2") != std::string::npos);
    link.readings({{"outside", "Outside", "°C", 1, 1}});
    CHECK(link.tick(40).empty() && link.tick(529).empty());
    link.readings({{"outside", "Outside", "°C", 2, 1}});
    out = link.tick(530);
    CHECK(out.size() == 1 && out[0].payload.find("\"value\":\"2.0\",") != std::string::npos);
    link.on_disconnected();
    CHECK(link.on_connected()[4].payload.find("\"value\":\"2.0\",") != std::string::npos);    // again, as the engine has let it go
    link.readings({});
    out = link.tick(2000);
    CHECK(out.size() == 1 && out[0].payload.empty());
}

static void what_is_measured_is_said()
{
    Reading room{"room", "Room", "°C", 21.5, 1};
    Offer target{Offer::Kind::Number, "target", "Target"};
    target.value = 20;
    target.unit = "°C";
    const std::string without = page_payload({room}, {target}, {}, 1);
    CHECK(without.find("measures") == std::string::npos);
    room.measures = target.measures = "temperature";
    const std::string page = page_payload({room}, {target}, {}, 1);
    const std::string said = R"("unit":"°C","measures":"temperature"})";
    const size_t first = page.find(said);
    CHECK(first != std::string::npos && page.find(said, first + 1) != std::string::npos);
}

static void a_measurement_may_be_a_text()
{
    const auto says = [](const std::string &text) {
        const std::string page = page_payload({{"door", "Door", "", std::nullopt, 0, text}}, {}, {}, 1);
        const size_t from = page.find("\"value\":") + 8;
        return page.substr(from, page.rfind("}}]}") - from);
    };
    CHECK(says("Open") == "\"Open\"");
    CHECK(says("") == "null");
    CHECK(says("21 °C 🚪 \"wide\"\n") == R"("21 °C 🚪 \"wide\"")");
    CHECK(says("a\xff\xc3z\xed\xa0\x80\xf0\x9f") == "\"az\"");  // Not UTF-8
    CHECK(says(std::string(23, 'x') + "é") == "\"" + std::string(23, 'x') + "é\"");
    CHECK(says(std::string(24, 'x') + "é") == "\"" + std::string(24, 'x') + "…\"");
    CHECK(says("  ") == "null");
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

using Kind = Offer::Kind;

static LinkState board()
{
    LinkConfig config{"xlinx", "desk", "9c41e0", Capabilities{"{}", "{}", "{}"}};
    config.offers = true;
    LinkState link(std::move(config));
    link.offers({{Kind::Switch, "pump", "Pump", false}, {Kind::Number, "level", "Level", {}, 40, 0, 100, 5, "%"}, {Kind::Button, "gate", "Open the gate"}});
    link.on_connected();
    return link;
}

static void ask(LinkState &link, const std::string &what, const std::string &op, const std::string &args, const std::string &id,
                int n = 1, bool retained = false)
{
    const std::string body = "{\"context_id\":\"main\",\"op\":\"" + op + "\",\"args\":" + args + ",\"input\":{\"device_id\":\"knob\",\"boot\":\"b\",\"n\":" +
                             std::to_string(n) + "},\"correlation_id\":\"" + id + "\"}";
    CHECK(link.on_message("xlinx/endpoints/device:desk/v1/ops/" + what, body.data(), body.size(), retained));
}

static void others_change_what_the_board_offers()
{
    LinkState link = board();
    CHECK(link.subscriptions().back() == "xlinx/endpoints/device:desk/v1/ops/+");
    link.offers({{Kind::Switch, "pump", "Pump", true}, {Kind::Number, "level", "Level", {}, 0.3f, 0, 1, 0.1, ""}, {Kind::Button, "gate", "Gate"}});
    auto out = link.tick(0);
    CHECK(out.size() == 1);
    CHECK(out[0].payload == R"({"v":1,"seq":2,"affordances":[{"id":"pump","kind":"toggle","label":"Pump","writes":true,"state":{"on":true}},)"
                            R"({"id":"level","kind":"range","label":"Level","writes":true,"state":{"value":0.3,"min":0,"max":1,"step":0.1}},)"
                            R"({"id":"gate","kind":"action","label":"Gate","writes":true,"state":{}}]})");
    ask(link, "pump", "flip", "{\"on\":false}", "c1", 7);
    auto asked = link.asked();
    CHECK(asked.size() == 1 && asked[0].offer == "pump" && !asked[0].on);
    CHECK(link.asked().empty() && link.tick(10).empty());      // nothing is said before it is done
    link.offers({{Kind::Switch, "pump", "Pump", false}});
    CHECK(link.tick(11).empty());
    link.done(asked[0]);
    out = link.tick(12);                                        // at once, however short the time since the last page
    CHECK(out.size() == 2 && out[0].topic == "xlinx/devices/desk/v1/cmd/status/c1" && out[0].payload == R"({"success":true})");
    CHECK(out[0].qos == 1 && !out[0].retain);
    CHECK(out[1].payload.find(R"("on":false)") != std::string::npos);
    CHECK(out[1].payload.find(R"("applied_input":{"knob":{"boot":"b","n":7}})") != std::string::npos);
}

static void it_says_why_not()
{
    LinkState link = board();
    link.tick(0);
    ask(link, "pump", "flip", "{\"on\":true}", "c1", 1);
    link.refuse(link.asked().at(0), "The tank is empty");
    auto out = link.tick(1);
    CHECK(out.size() == 2 && out[0].payload == R"({"success":false,"error_key":"op.failed","text":"The tank is empty"})");
    CHECK(has(out[1], R"("on":false)"));                         // It is as it was, without being said again
    ask(link, "pump", "flip", "{\"on\":true}", "c1", 1);
    CHECK(has(link.tick(2).at(0), "The tank is empty"));         // The same words again
    // 64 bytes at most, and never half a letter
    const std::string sixty = std::string(62, 'a');
    CHECK(answer_payload("op.failed", sixty + "ü").find("aü\"") != std::string::npos);
    CHECK(answer_payload("op.failed", sixty + "üb").find(std::string(61, 'a') + "…\"") != std::string::npos);
    CHECK(page_payload({{"t", "T", "", 1.0, 0, "", "drop"}}, {{Kind::Button, "b", "B", {}, {}, 0, 0, 0, "", "gear"}}, {}, 1) ==
          R"({"v":1,"seq":1,"affordances":[{"id":"t","kind":"reading","label":"T","icon":"drop","state":{"value":"1"}},)"
          R"({"id":"b","kind":"action","label":"B","writes":true,"icon":"gear","state":{}}]})");
    Reading bell{"bell", "Bell", "", {}};
    bell.count = 3;
    CHECK(page_payload({bell}, {}, {}, 1, "b1") ==
          R"({"v":1,"seq":1,"affordances":[{"id":"bell","kind":"event","label":"Bell","state":{"run":"b1","count":3}}]})");
}

static void a_switch_never_goes_the_wrong_way()
{
    LinkState link = board();
    ask(link, "pump", "flip", "{\"on\":true}", "c1", 1);
    ask(link, "pump", "flip", "{\"on\":true}", "c2", 2);     // somebody else, who saw it off, too
    CHECK(link.asked().size() == 1);
    ask(link, "pump", "flip", "{}", "c3", 3);
    CHECK(link.asked().empty());
    const auto out = link.tick(0);
    CHECK(out.size() == 2 && out[0].topic.ends_with("/c2") && out[0].payload == R"({"success":true})");
    CHECK(out[1].payload == R"({"success":false,"error_key":"op.bad_args"})");
}

static void one_of_several_is_chosen()
{
    LinkState link = board();
    Offer wind{Kind::Choice, "wind", "Wind"};
    wind.options = {{"steady", "Steady"}, {"breeze", "Bree\"ze"}};
    link.offers({wind});
    CHECK(link.tick(0).at(0).payload.find(R"({"id":"wind","kind":"choice","label":"Wind","writes":true,"state":{"options":[)"
                                          R"({"id":"steady","label":"Steady"},{"id":"breeze","label":"Bree\"ze"}]}})") != std::string::npos);
    wind.selected = "steady";
    link.offers({wind});
    CHECK(has(link.tick(1000).at(0), R"("selected":"steady")"));
    ask(link, "wind", "choose", R"({"option":"breeze"})", "c1", 1);
    ask(link, "wind", "choose", R"({"option":"breeze"})", "c2", 2);     // it will be that already
    ask(link, "wind", "choose", R"({"option":"steady"})", "c3", 3);
    ask(link, "wind", "choose", R"({"option":"storm"})", "c4", 4);
    ask(link, "wind", "choose", "{}", "c5", 5);
    ask(link, "wind", "set", R"({"value":1})", "c6", 6);
    const auto asked = link.asked();
    CHECK(asked.size() == 2 && asked[0].option == "breeze" && asked[1].option == "steady");
    const auto out = link.tick(1001);
    CHECK(out.size() == 4 && has(out[0], "true") && has(out[1], "op.unknown_option") && has(out[2], "op.bad_args") && has(out[3], "op.unsupported"));
}

static void a_step_that_comes_while_the_board_says_how_it_is_isnt_lost()
{
    LinkState link = board();
    ask(link, "level", "nudge", "{\"delta\":1}", "c1", 1);
    const auto first = link.asked().at(0);
    ask(link, "level", "nudge", "{\"delta\":1}", "c2", 2);   // while the board does the first
    link.offers({{Kind::Number, "level", "Level", {}, first.value, 0, 100, 5, "%"}});
    link.done(first);
    ask(link, "level", "nudge", "{\"delta\":1}", "c3", 3);
    const auto more = link.asked();
    CHECK(more.size() == 2 && more[0].value == first.value + 5 && more[1].value == first.value + 10);
}

static void a_number_stays_within_its_limits()
{
    LinkState link = board();
    ask(link, "level", "nudge", "{\"delta\":2}", "c1", 1);
    ask(link, "level", "nudge", "{\"delta\":1}", "c2", 2);   // on top of the one before
    ask(link, "level", "nudge", "{\"delta\":1000}", "c3", 3);
    ask(link, "level", "set", "{\"value\":-7}", "c4", 4);
    ask(link, "level", "set", "{\"value\":43.7}", "c5", 5);
    ask(link, "level", "set", "{\"value\":1e999}", "c6", 6);
    ask(link, "level", "set", "{\"value\":\"50\"}", "c7", 7);
    ask(link, "level", "invoke", "{}", "c8", 8);
    std::vector<double> values;
    for (const auto &a : link.asked()) {
        values.push_back(a.value);
    }
    CHECK((values == std::vector<double>{50, 55, 100, 0, 45}));
    const auto out = link.tick(0);
    CHECK(out.size() == 3 && out[0].payload.find("op.bad_args") != std::string::npos && out[2].payload.find("op.unsupported") != std::string::npos);
}

static void nothing_is_done_twice_or_late()
{
    LinkState link = board();
    ask(link, "gate", "invoke", "{}", "c1");
    ask(link, "gate", "invoke", "{}", "c1");                   // the broker may send one twice
    const auto asked = link.asked();
    CHECK(asked.size() == 1);
    link.done(asked[0]);
    CHECK(link.tick(0).size() == 2);
    ask(link, "gate", "invoke", "{}", "c1");
    CHECK(link.asked().empty());
    auto out = link.tick(1);
    CHECK(out.size() == 1 && out[0].payload == R"({"success":true})");     // its answer may have been lost
    ask(link, "gate", "invoke", "{}", "c2", 2, true);
    CHECK(link.asked().empty() && link.tick(2).empty());        // it lay on the broker
    ask(link, "fence", "invoke", "{}", "c3", 3);
    ask(link, "gate", "invoke", "{}", "a/b", 4);
    out = link.tick(3);
    CHECK(out.size() == 2 && out[0].payload.find("op.unknown_affordance") != std::string::npos && out[1].topic.ends_with("/page"));
    ask(link, "gate", "invoke", "{}", "c5", 5);
    link.on_disconnected();
    link.on_connected();
    CHECK(link.asked().empty());
    ask(link, "gate", "invoke", "{}", "c6", 6);
    const auto lost = link.asked();
    link.on_disconnected();
    link.on_connected();
    link.done(lost[0]);
    CHECK(link.tick(5000).empty());

    LinkState plain = make();
    plain.on_connected();
    const std::string body = "{\"op\":\"invoke\",\"correlation_id\":\"c\"}";
    CHECK(plain.on_message("xlinx/endpoints/device:knob-3f2a/v1/ops/gate", body.data(), body.size()));
    CHECK(plain.tick(0).empty());
}

static void a_caller_that_never_finishes_does_not_keep_the_page()
{
    LinkState link = board();
    ask(link, "pump", "flip", R"({"on":true})", "c1");
    ask(link, "gate", "invoke", "{}", "c2", 2);
    CHECK(link.asked().size() == 2 && link.tick(1000).empty());
    ask(link, "gate", "invoke", "{}", "c3", 3);
    CHECK(link.tick(2900).empty());
    auto out = link.tick(3000);
    CHECK(out.size() == 2 && has(out[0], "op.failed") && has(out[1], "op.failed"));     // c3 has some time left
    out = link.tick(4900);
    CHECK(out.size() == 2 && has(out[0], "op.failed") && has(out[1], R"("on":false)"));  // as it was said last
    CHECK(link.asked().empty());                                // c3 isn't done later than that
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

static std::string entries(int selected, int ack_n, bool editing = false, int volume = 35)
{
    return R"({"scene_stack_depth":1,"scene_id":"p","scene":{"type":"panel","title":"T","text":"","image":null,"entries":[)"
           R"({"id":"play","label":"Play","enabled":true,"on":true},{"id":"volume","label":"Volume","enabled":true,"range":)"
           R"({"affordance":"volume","value":)" + std::to_string(volume) + R"(,"min":0,"max":100,"step":5,"fast_step":5,"unit":"%"}},)"
           R"({"id":"speed","label":"Speed","enabled":true,"says":"1×"},{"id":"heat","label":"Heat","enabled":false,"range":)"
           R"({"affordance":"heat","value":1,"min":0,"max":9,"step":1,"fast_step":1,"unit":""}}],"selected_index":)"
           + std::to_string(selected) + (editing ? R"(,"editing":true)" : "") + R"(,"ack":{"boot":"9c41e0","n":)" + std::to_string(ack_n)
           + R"(},"app_away":false}})";
}

static LinkState with_rows()
{
    Capabilities caps{"{}", "{}", "{}"};
    caps.selects = {"push"};
    LinkState link(LinkConfig{"xlinx", "knob-3f2a", "9c41e0", caps});
    link.on_connected();
    send(link, entries(0, 0));
    return link;
}

static void a_push_on_a_value_changes_it_at_once()
{
    LinkState link = with_rows();
    CHECK(link.view(0).state.panel->entries[2].says == "1×");
    link.turn(1, 0);
    link.press("push", false, 1);           // 1 is the turn, 2 the press
    link.turn(2, 2);
    CHECK(link.view(3).state.panel->editing && link.view(3).shown == 1 && link.view(3).value == 45);
    CHECK(link.tick(50).size() == 3);
    send(link, entries(1, 1));                 // from before the press
    CHECK(link.view(60).state.panel->editing && link.view(60).shown == 1 && link.view(60).value == 45);
    send(link, entries(1, 2, true));
    CHECK(link.view(70).shown == 1 && link.view(70).value == 45);
    send(link, entries(1, 3, true, 45));
    CHECK(link.view(80).value == 45);
    link.press("push", false, 90);
    link.turn(1, 91);
    CHECK(!link.view(92).state.panel->editing && link.view(92).shown == 2);
    CHECK(link.view(92).state.panel->entries[1].range->value == 45);
    send(link, entries(1, 4, false, 45));
    CHECK(link.view(93).shown == 2);
}

static void a_key_beside_the_screen_ends_no_change()
{
    LinkState link = with_rows();
    link.turn(1, 0);
    link.press("push", false, 1);
    link.gesture("tap", "mute", 10);
    CHECK(link.view(11).state.panel->editing && link.view(11).shown == 1);
    const auto sent = link.tick(50);
    CHECK(!sent.empty() && sent.back().payload.find(R"("target":"mute")") != std::string::npos);
    link.turn(1, 60);
    CHECK(link.view(61).value == 40);
}

static void a_push_that_nobody_answers_is_taken_back()
{
    LinkState link = with_rows();
    link.gesture("tap", "volume", 0);
    link.turn(1, 1);
    CHECK(link.view(2).value == 40 && link.view(2).shown == 1);
    CHECK(!link.view(3000).state.panel->editing && link.view(3000).shown == 0);
    link.turn(-1, 3001);
    link.gesture("tap", "volume", 3002);
    link.on_disconnected();
    CHECK(!link.view(3003).state.panel->editing && link.view(3003).shown == 0);
}

static void only_what_can_be_changed_is()
{
    LinkState link = with_rows();
    link.press("push", false, 0);           // plays
    CHECK(!link.view(1).state.panel->editing);
    link.gesture("tap", "heat", 2);
    CHECK(!link.view(3).state.panel->editing && link.view(3).shown == 0);
    link.gesture("tap", "volume", 4);
    link.gesture("tap", "speed", 5);        // ends it, and goes there
    CHECK(!link.view(6).state.panel->editing && link.view(6).shown == 2);
    send(link, R"({"scene_stack_depth":1,"scene_id":"g","scene":null})");
    CHECK(!link.view(7).state.panel && link.view(7).shown == -1);
}

// The place that a finger has put a value to is shown at once, and by the rules for a turn: until the engine has dealt with it
static void a_finger_puts_a_value_where_it_is()
{
    // ack: the last input that the engine has dealt with
    const auto scene = [](int value, int ack = 0, const std::string &of = "a", const std::string &more = "") {
        return R"({"scene_stack_depth":1,"scene_id":"v","scene":{"type":"value","affordance":"position","title":"T","image":null,"value":)" +
               std::to_string(value) + R"(,"min":0,"max":7200,"step":5,"fast_step":145,"marks":[100],"unit":"s","ack":{"boot":"9c41e0","n":)" +
               std::to_string(ack) + R"(},"app_away":false,"view":"v-1","of":")" + of + "\"" + more + "}}";
    };
    LinkState link = make();
    link.on_connected();
    send(link, scene(0));
    link.drag("position", 0.5, "v-1", 1000);
    link.drag("position", 0.2501, "v-1", 1010);         // Past the mark, and in whole steps
    CHECK(link.view(1010).value == 1800);
    auto sent = link.tick(1060);
    CHECK(sent.size() == 1 && sent[0].payload.find(R"("range":"position","value":0.25)") != std::string::npos);
    send(link, scene(60));                      // Somebody else moved it, and the engine hasn't heard of the finger
    CHECK(link.view(1070).value == 1800);
    link.turn(1, 5000);                                 // By then nobody waits for it any more
    CHECK(link.view(5000).value == 65);
    link.tick(5100);
    // Turned on from there, and the engine takes one after the other
    link.drag("position", 0.5, "v-1", 9000);
    link.turn(1, 9010);
    CHECK(link.view(9010).value == 3605);
    sent = link.tick(9100);
    CHECK(sent.size() == 2 && sent[0].payload.find("drag") != std::string::npos && sent[1].payload.find("delta") != std::string::npos);
    send(link, scene(3600, 3));
    CHECK(link.view(9110).value == 3605);
    send(link, scene(3605, 4));
    CHECK(link.view(9120).value == 3605);
    send(link, scene(10, 4));
    CHECK(link.view(9130).value == 10);                 // Nothing of it is left
    // On another scene, or where nobody knows the value, it says nothing about what is there
    link.drag("position", 0.5, "v-1", 9200);
    send(link, scene(20, 4, "b"));
    CHECK(link.view(9210).value == 20);
    link.drag("volume", 0.5, "v-1", 9300);
    CHECK(link.view(9300).value == 20);
    send(link, scene(0, 4, "b", R"(,"unknown":true,"says":"–")"));
    link.drag("position", 0.5, "v-1", 9400);
    CHECK(link.view(9400).value == 0);
    CHECK(!link.tick(9500).empty());                    // But it is sent: a place needs no way to begin from
}

// The same for a value in a row, such as a part of an envelope
static void a_finger_puts_a_value_in_a_row()
{
    const auto volume = [](LinkState &link, uint32_t now_ms) { return link.view(now_ms).state.panel->entries[1].range->shown(); };
    LinkState link = with_rows();
    CHECK(volume(link, 0) == 35 && !link.view(0).state.panel->entries[1].range->ahead);
    link.drag("volume", 0.7, "v-1", 10);
    CHECK(volume(link, 10) == 70 && link.view(10).state.panel->entries[1].range->value == 35);     // What the app says is still that
    CHECK(link.tick(60).size() == 1);
    send(link, entries(0, 0, false, 41));               // Somebody else moved it, and the engine hasn't heard of the finger
    CHECK(volume(link, 70) == 70);
    send(link, entries(0, 1, false, 70));
    CHECK(volume(link, 80) == 70 && !link.view(80).state.panel->entries[1].range->ahead);
    send(link, entries(0, 1, false, 12));
    CHECK(volume(link, 90) == 12);
    link.drag("volume", 0.5, "v-1", 100);               // The engine may never say anything of it
    link.tick(150);
    CHECK(volume(link, 200) == 50 && volume(link, 4000) == 12);
    // A dial goes on from there, and what it did before the finger counts no more
    link.gesture("tap", "volume", 5000);                // 3
    link.turn(3, 5010);
    CHECK(link.view(5010).value == 27);
    link.drag("volume", 0.6, "v-1", 5020);              // 4 is the turn, 5 the finger
    CHECK(link.view(5020).value == 60);
    link.turn(1, 5030);                                 // 6
    CHECK(link.view(5030).value == 65);
    CHECK(link.tick(5100).size() == 4);
    send(link, entries(1, 5, true, 60));
    CHECK(link.view(5110).value == 65);
    link.drag("volume", 0.2, "v-1", 5200);
    link.turn(1, 5210);
    link.gesture("tap", "volume", 5220);                // It stays where both have left it
    CHECK(!link.view(5230).state.panel->editing && volume(link, 5230) == 25);
    // Another page has none of it
    link.drag("volume", 0.9, "v-1", 5300);
    send(link, R"({"scene_stack_depth":1,"scene_id":"g","scene":null})");
    send(link, entries(0, 0));
    CHECK(volume(link, 5310) == 35);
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

static void a_turn_of_what_nobody_knows_is_sent_and_not_shown()
{
    LinkState link = make();
    link.on_connected();
    send(link, R"({"scene_stack_depth":1,"scene_id":"v","scene":{"type":"value","affordance":"heat","title":"Heat","image":null,)"
               R"("value":0,"min":0,"max":100,"step":5,"unit":"","unknown":true,"says":"–","ack":null,"app_away":false}})");
    link.turn(2, 1000);
    CHECK(link.view(1001).value == 0 && link.view(1001).state.value->unknown);
    CHECK(link.tick(1100).size() == 1);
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

static void a_program_can_draw_more_than_the_board_says()
{
    const std::string surfaces = R"({"surfaces":[{"id":"screen","role":"main_display"}]})";
    LinkState link(LinkConfig{"xlinx", "knob-3f2a", "9c41e0", Capabilities{"{\"components\":[]}", surfaces, "{}"}});
    const std::string draws = R"({"surfaces":{"screen":{"arxenal":12}}})";
    const std::string both = R"({"surfaces":[{"id":"screen","role":"main_display","arxenal":12}]})";
    CHECK(link.draws(draws));               // Before there is a connection: it says so with all else
    CHECK(link.tick(0).empty());
    const auto said = link.on_connected();
    CHECK(said.size() > 2 && said[2].topic == "xlinx/devices/knob-3f2a/v1/capabilities/surfaces" && said[2].payload == both);
    CHECK(link.draws(draws) && link.tick(10).empty());      // Nothing new
    CHECK(!link.draws(R"({"surfaces":{"other":{}}})") && link.tick(20).empty());
    CHECK(link.draws(""));                  // It is gone
    const auto out = link.tick(30);
    CHECK(out.size() == 1 && out[0].topic == "xlinx/devices/knob-3f2a/v1/capabilities/surfaces" && out[0].payload == surfaces && out[0].retain && out[0].qos == 1);
}

static void a_program_can_read_the_scene_by_itself()
{
    LinkState link = make();
    link.on_connected();
    CHECK(!link.view(0).said);
    const std::string scene = gallery(3, 0);
    link.on_message(STATE, scene.data(), scene.size());
    const auto view = link.view(0);
    CHECK(view.said && *view.said == scene);
    link.on_message(STATE, "{nope", 5);
    CHECK(!link.view(0).said && link.view(0).state.unreadable && *view.said == scene);
    link.on_message(STATE, scene.data(), scene.size());
    link.on_message(STATE, nullptr, LinkState::MAX_MESSAGE + 1);
    CHECK(!link.view(0).said);
}

int main()
{
    a_program_can_draw_more_than_the_board_says();
    a_program_can_read_the_scene_by_itself();
    a_trouble_is_kept_until_it_is_over();
    a_message_that_cannot_be_shown_says_so();
    a_press_says_if_it_was_long();
    connect_announces_and_subscribes();
    what_it_measures_goes_out_when_it_reads_differently();
    what_is_measured_is_said();
    a_measurement_may_be_a_text();
    turns_merge_count_and_move_ahead();
    the_same_control_of_another_app_is_another_scene();
    gestures_take_the_next_number();
    unacknowledged_turns_expire_and_nothing_goes_out_offline();
    other_topics_and_empty_state();
    an_unknown_scene_type_shows_nothing_and_keeps_input_working();
    version_reads_without_a_copy();
    a_tap_does_not_overtake_the_turn_before_it();
    turns_for_the_scene_before_do_not_move_the_new_one();
    others_change_what_the_board_offers();
    it_says_why_not();
    a_switch_never_goes_the_wrong_way();
    a_step_that_comes_while_the_board_says_how_it_is_isnt_lost();
    one_of_several_is_chosen();
    a_number_stays_within_its_limits();
    nothing_is_done_twice_or_late();
    a_caller_that_never_finishes_does_not_keep_the_page();
    a_scene_the_page_opened_by_itself_starts_where_the_engine_says();
    a_tap_is_for_the_picture_that_was_shown();
    many_rows_and_damaged_text();
    a_value_moves_in_steps_within_its_range();
    a_panel_highlights_only_if_the_engine_does();
    a_push_on_a_value_changes_it_at_once();
    a_key_beside_the_screen_ends_no_change();
    a_push_that_nobody_answers_is_taken_back();
    only_what_can_be_changed_is();
    a_finger_puts_a_value_where_it_is();
    a_finger_puts_a_value_in_a_row();
    a_wide_range_goes_faster_when_turned_fast();
    a_turn_of_what_nobody_knows_is_sent_and_not_shown();
    the_devices_menu();
    if (failures) {
        return 1;
    }
    std::puts("link_state: ok");
    return 0;
}
