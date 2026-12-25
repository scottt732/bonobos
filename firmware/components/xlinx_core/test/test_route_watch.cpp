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
        CHECK(!watch.should_move(&wifi, &wifi, 0));
        CHECK(!watch.should_move(&wifi, &cable, 1'000));
        CHECK(!watch.should_move(&wifi, &cable, 2'999));
        CHECK(watch.should_move(&wifi, &cable, 3'000));
        CHECK(!watch.should_move(&wifi, &cable, 3'010));
        CHECK(!watch.should_move(nullptr, &cable, 3'020));
        CHECK(!watch.should_move(&cable, &cable, 3'500));
        CHECK(!watch.should_move(&cable, &cable, 60'000));
    }
    {   // A cable that comes and goes starts the wait again
        RouteWatch watch;
        CHECK(!watch.should_move(&wifi, &cable, 0));
        CHECK(!watch.should_move(&wifi, &wifi, 1'500));
        CHECK(!watch.should_move(&wifi, &cable, 1'600));
        CHECK(!watch.should_move(&wifi, &cable, 2'500));
        CHECK(watch.should_move(&wifi, &cable, 3'600));
    }
    {   // Nothing to move without a connection, and nowhere to go without a network
        RouteWatch watch;
        CHECK(!watch.should_move(nullptr, &cable, 0));
        CHECK(!watch.should_move(nullptr, &cable, 9'000));
        CHECK(!watch.should_move(&cable, nullptr, 9'000));
        CHECK(!watch.should_move(&cable, nullptr, 20'000));
    }
    {   // Asked and not done: asks again, but not at every look
        RouteWatch watch;
        CHECK(!watch.should_move(&wifi, &cable, 0));
        CHECK(watch.should_move(&wifi, &cable, 2'000));
        CHECK(!watch.should_move(&wifi, &cable, 3'999));
        CHECK(watch.should_move(&wifi, &cable, 4'000));
    }
    {   // The clock starts again after 49 days
        RouteWatch watch;
        CHECK(!watch.should_move(&wifi, &cable, UINT32_MAX - 500));
        CHECK(!watch.should_move(&wifi, &cable, 1'000));
        CHECK(watch.should_move(&wifi, &cable, 1'600));
    }
    std::puts("route watch ok");
}
