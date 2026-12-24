#include <cstdio>
#include <map>
#include "xlinx_settings.hpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace xlinx_link;

static std::optional<Settings> from(std::map<std::string, std::string> values)
{
    return settings_from([&](const char *key) -> std::optional<std::string> {
        auto it = values.find(key);
        return it == values.end() ? std::nullopt : std::optional<std::string>(it->second);
    });
}

int main()
{
    auto s = from({{"xlinx.uri", "mqtt://broker.example:1883"}, {"xlinx.username", "knob"}, {"xlinx.password", "pw"}});
    CHECK(s && s->uri == "mqtt://broker.example:1883" && s->username == "knob" && s->password == "pw" && s->prefix == "xlinx");
    CHECK(from({{"xlinx.uri", "mqtts://broker:8883"}, {"xlinx.prefix", "lab"}})->prefix == "lab");
    CHECK(!from({}));
    CHECK(!from({{"xlinx.uri", "http://broker"}}));

    CHECK(uri_from("10.0.0.5") == "mqtt://10.0.0.5");
    CHECK(uri_from(" broker.local:1884 ") == "mqtt://broker.local:1884");
    CHECK(uri_from("mqtt://a-b_c:1") == "mqtt://a-b_c:1");
    CHECK(uri_from("mqtts://example.com:65535") == "mqtts://example.com:65535");
    for (const char *wrong : {"", "  ", "mqtt://", "http://broker", "ws://broker", "a b", "broker:", "broker:x", "broker:0",
                              "broker:65536", "broker:123456", "broker:1:2", "me:secret@broker", "broker/path", ".local", "-a"}) {
        CHECK(!uri_from(wrong));
    }
    CHECK(address_of("mqtt://10.0.0.5:1883") == "10.0.0.5:1883");
    CHECK(address_of("mqtts://example.com") == "mqtts://example.com");
    CHECK(address_of("mqtt://me:p@ss@broker:1") == "broker:1");
    CHECK(address_of("").empty());

    CHECK(same_broker("mqtt://me:pw@Broker.local:1883", "mqtt://broker.local:1884"));
    CHECK(same_broker("mqtt://broker", "mqtts://broker:8883") && !same_broker("mqtts://broker", "mqtt://broker"));
    CHECK(same_broker("mqtt://[fd00::1]:1883", "mqtt://[FD00::1]") && !same_broker("mqtt://[fd00::1]", "mqtt://[fd00::2]"));
    CHECK(!same_broker("mqtt://10.0.0.5", "mqtt://10.0.0.50") && !same_broker("mqtt://10.0.0.5", "") && same_broker("", ""));

    CHECK(allowed_key("xlinx.password") && allowed_key("xlinx.prefix"));
    CHECK(!allowed_key("wallpaper") && !allowed_key("xlinx.") && !allowed_key("xlinx.uri.x"));

    const uint8_t mac[6] = {0x30, 0xed, 0xa0, 0x12, 0x3f, 0x2a};
    CHECK(device_id_from_mac(mac) == "knob-3f2a");

    if (failures) {
        return 1;
    }
    std::puts("settings: ok");
    return 0;
}
