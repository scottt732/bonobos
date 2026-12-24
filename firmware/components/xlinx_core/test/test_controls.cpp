// sdks/esp-idf/xlinx/xlinx_core/test/test_controls.cpp
#include <cstdio>
#include <string>
#include "xlinx/controls.hpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace xlinx;
using Event = Button::Event;

static const std::string STATE = "xlinx/endpoints/device:lamp-3f2a/v1/state";
static const std::string ENGINES = "xlinx/engine/+/v1/availability", WEB = "xlinx/engine/+/v1/web";
static const std::string FIRST = "xlinx/engine/xlinx@one/v1/", SECOND = "xlinx/engine/xlinx@two/v1/";

// A volume knob and a key
static const std::string KEYS = R"(,{"id":"knob","type":"encoder","input":{"kind":"relative","means":"volume"}},)"
                                R"({"id":"next","type":"button","input":{"kind":"press","means":"next"}})";

static LinkState make(const char *surfaces = "[]", const std::string &more = "")
{
    const std::string board = R"({"components":[{"id":"dial","type":"encoder","input":{"kind":"relative","role":"relative_input"}})" +
                              more + R"(],"surfaces":)" + surfaces + "}";
    return LinkState(LinkConfig{"xlinx", "lamp-3f2a", "9c41e0", *capabilities_from_board(board.data(), board.size(), "lamp-3f2a")});
}

static void say(LinkState &link, const std::string &topic, const std::string &body)
{
    CHECK(link.on_message(topic, body.data(), body.size()));
}

static void a_contact_that_bounces_is_one_press()
{
    Button b(false);
    CHECK(b.sample(true, 1000) == Event::Press);    // At once: there is nothing to wait for
    CHECK(b.sample(false, 1003) == Event::None && b.sample(true, 1006) == Event::None);
    CHECK(b.sample(true, 9000) == Event::None);     // However long
    CHECK(b.sample(false, 9010) == Event::None && b.sample(true, 9100) == Event::Press);
}

static void a_long_press_is_said_once_and_is_no_press()
{
    Button b(true);
    CHECK(b.sample(true, 1000) == Event::None && b.sample(true, 1499) == Event::None);
    CHECK(b.sample(true, 1500) == Event::Held && b.sample(true, 1600) == Event::None);
    CHECK(b.sample(false, 1700) == Event::None);
    CHECK(b.sample(true, 2000) == Event::None && b.sample(false, 2100) == Event::Press);
}

static void bound(LinkState &link, const std::string &rest)
{
    say(link, STATE, R"({"scene_id":"binding","scene":{"bound_app_id":"home@den","context_id":"den")" + rest + "}}");
}

static void a_board_hears_of_engines_only_if_it_has_to()
{
    using Topics = std::vector<std::string>;
    LinkState knob = make(R"([{"id":"screen"}])");
    CHECK((knob.subscriptions() == Topics{STATE}) && !knob.on_message(FIRST + "availability", "online", 6));
    CHECK((make().subscriptions() == Topics{STATE, ENGINES}));
    CHECK((make("[]", KEYS).subscriptions() == Topics{STATE, ENGINES, WEB}));
    CHECK((make(R"([{"id":"screen"}])", KEYS).subscriptions() == Topics{STATE, ENGINES, WEB}));
}

static void the_light_says_what_a_person_can_do()
{
    LinkState link = make();
    StatusLight light;
    CHECK(light.says(link.view(0), 0) == Light::Offline);
    link.on_connected();
    CHECK(light.says(link.view(0), 0) == Light::Waiting);
    bound(link, "");
    CHECK(light.says(link.view(0), 0) == Light::Ready);     // Only the app knows what does something
    bound(link, R"(,"controls":[])");
    CHECK(light.says(link.view(0), 0) == Light::Waiting);   // There, but of no use here
    const uint32_t before = link.version(0);
    bound(link, R"(,"controls":["dial","press"])");
    CHECK(link.version(0) != before);
    CHECK(light.says(link.view(0), 0) == Light::Ready && light.lit(link.view(0), 0));

    light.used("press", link.view(1000), 1000);
    CHECK(light.says(link.view(1000), 1000) == Light::Ready);
    light.used("press.long", link.view(1000), 1000);
    CHECK(light.says(link.view(1599), 1599) == Light::Refused && light.says(link.view(1600), 1600) == Light::Ready);
    int blinks = 0;
    light.used("press.long", link.view(2000), 2000);
    for (uint32_t t = 2001; t < 2600; ++t) {
        blinks += !light.lit(link.view(t), t - 1) && light.lit(link.view(t), t);
    }
    CHECK(blinks == 3);

    link.on_disconnected();
    CHECK(light.says(link.view(3000), 3000) == Light::Offline);
    link.on_connected();
    say(link, STATE, R"({"scene_id":"binding","scene":{"bound_app_id":null}})");
    CHECK(light.says(link.view(3000), 3000) == Light::Waiting);
    bound(link, R"(,"controls":{"dial":1})");
    CHECK(!link.view(3000).state.controls);
}

static void the_light_says_once_that_something_went_wrong()
{
    LinkState link = make();
    StatusLight light;
    link.on_connected();
    const std::string rest = R"(,"controls":["press"],"notice":{"id":"a81f","text":"That didn't work","ok":)";
    bound(link, rest + "false}");
    CHECK(light.says(link.view(0), 0) == Light::Refused && light.says(link.view(599), 599) == Light::Refused);
    bound(link, rest + "false}");           // The same scene again
    CHECK(light.says(link.view(600), 600) == Light::Ready && light.says(link.view(700), 700) == Light::Ready);
    bound(link, R"(,"controls":["press"],"notice":{"id":"b2","text":"Saved","ok":true})");
    CHECK(light.says(link.view(800), 800) == Light::Ready);
}

static void what_is_made_for_one_thing_waits_for_an_engine_that_knows()
{
    LinkState link = make("[]", KEYS);
    StatusLight light;
    link.on_connected();
    bound(link, R"(,"controls":["dial"])");
    const auto sends = [&](uint32_t at) {
        link.turn("knob", 1, at);
        link.press("next", false, at);
        return link.tick(at + 100).size();
    };
    CHECK(sends(0) == 0);
    say(link, FIRST + "availability", "online");
    CHECK(sends(1000) == 0);
    light.used("next", link.view(1000), 1000);
    CHECK(light.says(link.view(1000), 1000) == Light::Refused);
    say(link, FIRST + "web", R"({"pages":[]})");            // From before means
    CHECK(sends(2000) == 0);
    link.press("press", false, 2500);                       // The others go on
    CHECK(link.tick(2500).size() == 1);
    say(link, FIRST + "web", R"({"pages":[],"understands":["later","means"]})");
    CHECK(sends(3000) == 2 && link.view(3000).held_back.empty());
    say(link, SECOND + "availability", "online");           // It hears the same inputs
    CHECK(sends(4000) == 0);
    say(link, SECOND + "availability", "offline");
    CHECK(sends(5000) == 2);
    say(link, FIRST + "web", R"({"pages":[]})");            // An older one has taken its place
    CHECK(sends(6000) == 0);
    say(link, FIRST + "web", R"({"understands":["means"]})");
    say(link, FIRST + "availability", "offline");
    CHECK(sends(7000) == 0);
    link.on_disconnected();
    link.on_connected();
    say(link, FIRST + "availability", "online");
    bound(link, "");
    CHECK(sends(8000) == 0);                                // It has to be said again
}

static void turned_controls_have_turns_of_their_own()
{
    LinkState link = make("[]", KEYS);
    link.on_connected();
    say(link, FIRST + "availability", "online");
    say(link, FIRST + "web", R"({"understands":["means"]})");
    link.turn("knob", 1, 0);
    link.turn("dial", 2, 10);
    link.turn("knob", 1, 20);
    CHECK(link.tick(39).empty());
    const auto first = link.tick(40), second = link.tick(50);
    CHECK(first.size() == 1 && first[0].payload == R"({"control":"knob","payload":{"delta":2},"input":{"boot":"9c41e0","n":1}})");
    CHECK(second.size() == 1 && second[0].payload == R"({"control":"dial","payload":{"delta":2},"input":{"boot":"9c41e0","n":2}})");
    link.turn("knob", 3, 100);
    link.press("next", false, 101);
    const auto both = link.tick(101);                       // What was turned before the press goes first
    CHECK(both.size() == 2 && both[0].payload.find("knob") != std::string::npos && both[1].payload.find("next") != std::string::npos);
    link.turn("knob", 1, 200);
    link.on_disconnected();
    link.on_connected();
    CHECK(link.tick(300).empty());
}

static void what_an_engine_left_behind_is_not_ready()
{
    LinkState link = make();
    StatusLight light;
    link.on_connected();
    bound(link, R"(,"controls":["dial"])");
    CHECK(light.says(link.view(0), 0) == Light::Ready);     // This login may not read the engine's topic
    say(link, FIRST + "availability", "online");
    CHECK(light.says(link.view(0), 0) == Light::Ready);
    say(link, FIRST + "availability", "offline");
    CHECK(light.says(link.view(0), 0) == Light::Waiting);
    light.used("press", link.view(0), 0);
    CHECK(light.says(link.view(0), 0) == Light::Waiting);   // Nobody refused it
    say(link, SECOND + "availability", "online");
    CHECK(light.says(link.view(0), 0) == Light::Ready);
    say(link, SECOND + "availability", "offline");
    link.on_disconnected();
    link.on_connected();
    bound(link, R"(,"controls":["dial"])");
    CHECK(light.says(link.view(0), 0) == Light::Ready);     // All of it comes again
    CHECK(!link.on_message("xlinx/engine/v1/availability", "offline", 7));
}

int main()
{
    a_contact_that_bounces_is_one_press();
    a_long_press_is_said_once_and_is_no_press();
    a_board_hears_of_engines_only_if_it_has_to();
    the_light_says_what_a_person_can_do();
    the_light_says_once_that_something_went_wrong();
    what_is_made_for_one_thing_waits_for_an_engine_that_knows();
    turned_controls_have_turns_of_their_own();
    what_an_engine_left_behind_is_not_ready();
    std::puts(failures ? "controls: FAILED" : "controls: ok");
    return failures ? 1 : 0;
}
