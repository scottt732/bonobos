#include <cstdio>
#include <cstdlib>
#include <random>
#include "ha_session.hpp"

using namespace ha_link;

static int s_failed = 0;
#define CHECK(cond) do { if (!(cond)) { s_failed++; printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static const Identity ID = {"bonobos-a1b2c3", "BonobOS", "AA:BB:CC:A1:B2:C3", "Waveshare", "Board 1", true};
static const std::vector<std::string> ENTITIES = {"binary_sensor.tap", "switch.tap", "switch.tap#level"};

static const std::vector<Sensor> SENSORS = {
    {.id = "signal", .name = "Signal", .icon = "", .number = true, .unit = "dBm", .device_class = "signal_strength", .step = 5, .value = "-60"},
    {.id = "network", .name = "Network", .icon = "mdi:wifi", .unit = "", .device_class = "", .value = "home"},
    {.id = "empty", .name = "Empty", .icon = "", .unit = "", .device_class = "", .value = ""},
};

static std::string frame(uint8_t type, const std::string &body = "")
{
    return std::string(1, '\0') + static_cast<char>(body.size()) + static_cast<char>(type) + body;
}

static std::string str(uint8_t field, const std::string &value)
{
    return std::string(1, static_cast<char>(field << 3 | 2)) + static_cast<char>(value.size()) + value;
}

struct Peer {
    std::vector<std::pair<size_t, std::string>> states;
    std::vector<ActionReply> replies;
    std::string voice_log, voice_pcm;
    VoiceHandler voice{
        [this](bool ok) { voice_log += ok ? "ready " : "refused "; },
        [this](VoiceEvent e, const VoiceHandler::Data &d) {
            voice_log += std::to_string(static_cast<int>(e));
            for (const auto &[k, v] : d) { voice_log += ":" + k + "=" + v; }
            voice_log += " ";
        },
        [this](const uint8_t *p, size_t n) { voice_pcm.append(reinterpret_cast<const char *>(p), n); },
        [] {}};
    Session session{ID, ENTITIES, [this](size_t i, const std::string &s) { states.emplace_back(i, s); },
                    [this](const ActionReply &r) { replies.push_back(r); }, &voice};
    std::string out;

    explicit Peer(const std::vector<Sensor> *sensors = nullptr)
    {
        if (sensors) {
            session.offer(*sensors);
        }
    }

    bool send(const std::string &bytes)
    {
        out.clear();
        return session.receive(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), out);
    }
};

static bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

static void test_handshake()
{
    Peer p;
    CHECK(p.send(frame(1, str(1, "Home Assistant"))));
    // major 1, minor 14, version, name
    CHECK(p.out == frame(2, std::string("\x08\x01\x10\x0e", 4) + str(3, API_VERSION_TEXT) + str(4, ID.name)));
    CHECK(p.send(frame(3)));
    CHECK(p.out == frame(4));
    CHECK(p.send(frame(9)));
    CHECK(p.out[2] == 10 && has(p.out, str(3, ID.mac)) && has(p.out, str(13, "BonobOS") + "\x88\x01\x07"));
    CHECK(p.send(frame(11)));
    CHECK(p.out == frame(19));
    CHECK(p.send(frame(7)));
    CHECK(p.out == frame(8));
    CHECK(!p.send(frame(5)));
    CHECK(p.out == frame(6));
}

static void test_states()
{
    Peer p;
    CHECK(!p.session.subscribed());
    CHECK(p.send(frame(38)));
    CHECK(p.session.subscribed());
    CHECK(p.out == frame(39, str(1, ENTITIES[0])) + frame(39, str(1, ENTITIES[1])) +
          frame(39, str(1, "switch.tap") + str(2, "level")));
    CHECK(p.send(frame(40, str(1, "switch.tap") + str(2, "7") + str(3, "level"))));
    CHECK(p.states.size() == 1 && p.states[0].first == 2 && p.states[0].second == "7");
    p.states.clear();
    CHECK(p.send(frame(40, str(1, "switch.tap") + str(2, "unknown"))));
    CHECK(p.send(frame(40, str(1, "switch.other") + str(2, "on"))));
    CHECK(p.send(frame(40, str(1, "switch.tap") + str(2, "x") + str(3, "some_attribute"))));
    CHECK(p.states.size() == 1 && p.states[0].first == 1 && p.states[0].second == "unknown");
}

static std::string key(char number) { return std::string("\x0d", 1) + number + std::string(3, '\0'); }

static void test_sensors()
{
    Peer p(&SENSORS);
    CHECK(p.send(frame(11)));
    const std::string listed_key = std::string("\x15\x01\0\0\0", 5);
    // The category is diagnostic. There is no state class, as with one Home Assistant keeps statistics forever.
    CHECK(p.out == frame(16, str(1, "signal") + listed_key + str(3, "Signal") + str(6, "dBm") + str(9, "signal_strength") +
                         "\x68\x02") +
          frame(18, str(1, "network") + std::string("\x15\x02\0\0\0", 5) + str(3, "Network") + str(5, "mdi:wifi") + "\x38\x02") +
          frame(18, str(1, "empty") + std::string("\x15\x03\0\0\0", 5) + str(3, "Empty") + "\x38\x02") + frame(19));
    CHECK(!p.session.takes_sensors());
    CHECK(p.send(frame(20)));
    CHECK(p.session.takes_sensors());
    const std::string minus_60 = std::string("\x15\0\0\x70\xc2", 5);
    CHECK(p.out == frame(25, key(1) + minus_60) + frame(27, key(2) + str(2, "home")) + frame(27, key(3) + "\x18\x01"));
}

static void test_small_changes_are_not_worth_sending()
{
    CHECK(!worth_sending(SENSORS[0], "-60"));
    CHECK(!worth_sending(SENSORS[0], "-64"));
    CHECK(!worth_sending(SENSORS[0], "-56"));
    CHECK(worth_sending(SENSORS[0], "-65"));
    CHECK(worth_sending(SENSORS[0], "-55"));
    CHECK(worth_sending(SENSORS[0], ""));
    CHECK(!worth_sending(SENSORS[1], "home"));
    CHECK(worth_sending(SENSORS[1], "other"));
    Sensor unknown = SENSORS[0];
    unknown.value.clear();
    CHECK(worth_sending(unknown, "-60"));
    CHECK(!worth_sending(unknown, ""));
}

static void test_bytes_arrive_in_any_pieces()
{
    const std::string all = frame(38) + frame(40, str(1, "binary_sensor.tap") + str(2, "on")) + frame(7);
    for (size_t cut = 1; cut < all.size(); cut++) {
        Peer p;
        CHECK(p.send(all.substr(0, cut)));
        std::string replies = p.out;
        CHECK(p.send(all.substr(cut)));
        replies += p.out;
        CHECK(p.states.size() == 1 && p.states[0].second == "on");
        CHECK(replies.substr(replies.size() - 3) == frame(8));
    }
}

static void test_actions()
{
    Peer p;
    CHECK(!p.session.takes_actions());
    CHECK(p.send(frame(34)));
    CHECK(p.session.takes_actions());

    std::string out;
    Session::request(out, 300, {"light.on", {{"a", "b"}}, {{"c", "{{ d }}"}}, ""});
    CHECK(out == frame(35, str(1, "light.on") + str(2, str(1, "a") + str(2, "b")) +
                       str(3, str(1, "c") + str(2, "{{ d }}")) + std::string("\x30\xac\x02", 3)));

    out.clear();
    Session::request(out, 5, {"a.b", {}, {}, "{{ c }}"});
    CHECK(out == frame(35, str(1, "a.b") + "\x30\x05\x38\x01" + str(8, "{{ c }}")));
    CHECK(p.send(std::string("\0\x08\x82\x01\x08\x05\x10\x01", 8) + str(4, "{}")));
    CHECK(p.replies.size() == 1 && p.replies[0].data == "{}");
    p.replies.clear();

    CHECK(p.send(std::string("\0\x05\x82\x01\x08\xac\x02\x10\x01", 9)));
    CHECK(p.send(std::string("\0\x07\x82\x01\x08\x07", 6) + str(3, "bad")));
    CHECK(p.send(std::string("\0\x02\x82\x01\x1a\x7f", 6)));    // Malformed
    CHECK(p.replies.size() == 2);
    CHECK(p.replies[0].id == 300 && p.replies[0].success && p.replies[0].error.empty());
    CHECK(p.replies[1].id == 7 && !p.replies[1].success && p.replies[1].error == "bad");
}

static void test_voice()
{
    Peer p;
    CHECK(!p.session.takes_voice());
    CHECK(p.send(frame(89, "\x08\x01\x10\x01")));
    CHECK(p.session.takes_voice());
    CHECK(p.send(frame(91)));
    CHECK(p.send(frame(91, "\x10\x01")));
    CHECK(p.send(frame(92, "\x08\x04" + str(2, str(1, "text") + str(2, "hello")))));
    CHECK(p.send(frame(92)));               // Type 0 is left out of the message
    CHECK(p.voice_log == "ready refused 4:text=hello 0 ");
    const std::string pcm("\x00\x01\x02\x00", 4);
    CHECK(p.send(frame(106, str(1, pcm) + "\x10\x01")));
    CHECK(p.voice_pcm == pcm);
    CHECK(p.send(frame(89)));
    CHECK(!p.session.takes_voice());

    std::string out;
    Session::voice_start(out, "abc");
    CHECK(out == frame(90, "\x08\x01" + str(2, "abc") + "\x18\x01"));
    out.clear();
    Session::voice_abort(out);
    CHECK(out == frame(90));
    out.clear();
    Session::voice_audio(out, pcm.data(), pcm.size(), false);
    Session::voice_audio(out, nullptr, 0, true);
    CHECK(out == frame(106, str(1, pcm)) + frame(106, str(1, "") + "\x10\x01"));
    out.clear();
    Session::watch(out, "switch.tap");
    CHECK(out == frame(39, str(1, "switch.tap")));
}

static void test_unknown_messages_are_ignored()
{
    Peer p;
    // Type 149 needs a two-byte varint
    CHECK(p.send(std::string("\0\0\x95\x01", 4) + frame(7)));
    CHECK(p.out == frame(8));
    // Unknown fields of each kind before the ones that matter
    CHECK(p.send(frame(40, std::string("\x48\x07\x55zzzz\x51zzzzzzzz", 16) + str(1, "switch.tap") + str(2, "on"))));
    CHECK(p.states.size() == 1);
}

static void test_bad_input_closes()
{
    CHECK(!Peer().send(std::string("\x01\x00\x10", 3)));                // Wants encryption
    CHECK(!Peer().send("GET / HTTP/1.1\r\n"));
    CHECK(!Peer().send(std::string("\0\xff\xff\xff\x7f\x01", 6)));      // Far too large
    CHECK(!Peer().send(std::string("\0\xff\xff\xff\xff\xff\xff", 7)));  // Endless length
    Peer p;
    CHECK(p.send(frame(40, std::string("\x0a\x7f""abc", 5))));          // Text longer than the message
    CHECK(p.send(frame(40, std::string("\x0a", 1))));
    CHECK(p.states.empty());
}

static void test_random_input_is_survived()
{
    std::mt19937 rng(1);
    for (int round = 0; round < 20000; round++) {
        Peer p;
        std::string bytes;
        for (int i = 0; i < 4; i++) {
            std::string body;
            for (unsigned n = rng() % 24; n > 0; n--) {
                body += static_cast<char>(rng());
            }
            bytes += frame(static_cast<uint8_t>(rng() % 128), body);
            bytes += std::string(1, '\0') + static_cast<char>(body.size()) + "\x82\x01" + body;
        }
        if (rng() % 4 == 0) {
            bytes[rng() % bytes.size()] = static_cast<char>(rng());
        }
        p.send(bytes);
    }
}

int main()
{
    test_handshake();
    test_states();
    test_actions();
    test_sensors();
    test_small_changes_are_not_worth_sending();
    test_voice();
    test_bytes_arrive_in_any_pieces();
    test_unknown_messages_are_ignored();
    test_bad_input_closes();
    test_random_input_is_survived();
    printf(s_failed ? "%d checks failed\n" : "all passed\n", s_failed);
    return s_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
