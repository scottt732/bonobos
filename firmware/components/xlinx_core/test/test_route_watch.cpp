// sdks/esp-idf/xlinx/xlinx_core/test/test_route_watch.cpp
#include "xlinx/route_watch.hpp"

#include <cstdio>
#include <cstdlib>

using xlinx::RouteWatch;

#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

int main()
{
    const int wifi = 0, cable = 0;
    {   // Moves to the cable once it has been there for a while, and once only
        RouteWatch watch;
        CHECK(!watch.should_try(&wifi, &wifi, 0));
        CHECK(!watch.should_try(&wifi, &cable, 1'000));
        CHECK(!watch.should_try(&wifi, &cable, 2'999));
        CHECK(watch.should_try(&wifi, &cable, 3'000));
        CHECK(!watch.should_try(&wifi, &cable, 3'010));
        CHECK(!watch.should_try(nullptr, &cable, 3'020));
        CHECK(!watch.should_try(&cable, &cable, 3'500));
        CHECK(!watch.should_try(&cable, &cable, 60'000));
    }
    {   // A cable that comes and goes starts the wait again
        RouteWatch watch;
        CHECK(!watch.should_try(&wifi, &cable, 0));
        CHECK(!watch.should_try(&wifi, &wifi, 1'500));
        CHECK(!watch.should_try(&wifi, &cable, 1'600));
        CHECK(!watch.should_try(&wifi, &cable, 2'500));
        CHECK(watch.should_try(&wifi, &cable, 3'600));
    }
    {   // Nothing to move without a connection, and nowhere to go without a network
        RouteWatch watch;
        CHECK(!watch.should_try(nullptr, &cable, 0));
        CHECK(!watch.should_try(nullptr, &cable, 9'000));
        CHECK(!watch.should_try(&cable, nullptr, 9'000));
        CHECK(!watch.should_try(&cable, nullptr, 20'000));
    }
    {   // The broker can't be reached that way: tries again, but not all the time
        RouteWatch watch;
        CHECK(!watch.should_try(&wifi, &cable, 0));
        CHECK(watch.should_try(&wifi, &cable, 2'000));
        CHECK(!watch.should_try(&wifi, &cable, 16'999));
        CHECK(watch.should_try(&wifi, &cable, 17'000));
        // Plugged in again, it is another chance
        CHECK(!watch.should_try(&wifi, &wifi, 17'500));
        CHECK(!watch.should_try(&wifi, &cable, 18'000));
        CHECK(watch.should_try(&wifi, &cable, 20'000));
    }
    {   // The clock starts again after 49 days
        RouteWatch watch;
        CHECK(!watch.should_try(&wifi, &cable, UINT32_MAX - 500));
        CHECK(!watch.should_try(&wifi, &cable, 1'000));
        CHECK(watch.should_try(&wifi, &cable, 1'600));
    }
    const auto is = [](const char *uri, const char *host, int port) {
        const auto place = xlinx::place_of(uri);
        return place && place->host == host && place->port == port;
    };
    CHECK(is("mqtt://broker.example", "broker.example", 1883) && is("mqtts://my-mac.local:47320", "my-mac.local", 47320));
    CHECK(is("wss://broker.example/mqtt", "broker.example", 443) && is("ws://10.0.0.5:9001/a:b@c", "10.0.0.5", 9001));
    CHECK(is("mqtt://name:pass@broker.example:1", "broker.example", 1) && is("mqtt://[2001:db8::1]:5", "2001:db8::1", 5));
    CHECK(is("mqtt://[2001:db8::1]", "2001:db8::1", 1883));
    for (const char *odd : {"", "broker.example", "http://broker.example", "mqtt://", "mqtt://a:", "mqtt://a:0", "mqtt://a:65536", "mqtt://a:1x", "mqtt://:5", "mqtt://a:99999999999999"}) {
        CHECK(!xlinx::place_of(odd));
    }
    std::puts("route watch ok");
}
