// sdks/esp-idf/xlinx/xlinx_core/test/test_input.cpp
#include <cstdio>
#include "xlinx/input.hpp"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace xlinx;

static void boot_and_counter()
{
    CHECK(make_boot_id(0x129c41e0) == "9c41e0");
    CHECK(make_boot_id(0x5) == "000005");
    InputCounter c(make_boot_id(0x9c41e0));
    CHECK(c.boot() == "9c41e0");
    CHECK(c.last() == 0);
    CHECK(c.next() == 1);
    CHECK(c.next() == 2);
}

static void merging()
{
    StepMerger m;
    CHECK(!m.take(0));
    m.add(1, 100);
    m.add(2, 120);
    CHECK(!m.take(139));                    // window still open
    CHECK(m.take(140) == 3);
    CHECK(!m.take(200));                    // nothing left
    m.add(1, 300);
    m.add(-1, 310);
    CHECK(!m.take(400));                    // turned back: nothing to send
    m.add(2, 0xFFFFFFF0u);                  // clock wraps
    CHECK(m.take(0x18) == 2);
}

static void selection_moves_ahead_and_settles()
{
    Selection s;
    s.scene(3, Mark{"9c41e0", 117}, "9c41e0");
    CHECK(s.shown(0, 239, 0) == 3);
    s.sent(118, 5, 10);
    CHECK(s.shown(0, 239, 20) == 8);        // moves at once
    // The app processed 118: its scene already includes the 5
    s.scene(8, Mark{"9c41e0", 118}, "9c41e0");
    CHECK(s.shown(0, 239, 30) == 8);        // no double count
}

static void ack_from_another_boot_acknowledges_nothing()
{
    Selection s;
    s.sent(1, 2, 0);
    s.scene(5, Mark{"old111", 118}, "9c41e0");  // knob restarted, app still says 118
    CHECK(s.shown(0, 99, 10) == 7);
    s.scene(5, std::nullopt, "9c41e0");        // newly bound app: no ack at all
    CHECK(s.shown(0, 99, 10) == 7);
}

static void unacknowledged_deltas_expire()
{
    Selection s;
    s.scene(10, std::nullopt, "b");
    s.sent(1, -3, 0);
    CHECK(s.shown(0, 99, 2999) == 7);
    CHECK(s.shown(0, 99, 3000) == 10);      // dropped after three seconds
}

static void clamps()
{
    Selection s;
    s.scene(1, std::nullopt, "b");
    s.sent(1, -5, 0);
    CHECK(s.shown(0, 9, 0) == 0);
    s.sent(2, 50, 0);
    CHECK(s.shown(0, 9, 0) == 9);
    CHECK(s.shown(0, -1, 0) == 0);          // empty gallery
    s.clear();
    CHECK(s.shown(0, 9, 0) == 0);
}

static void each_message_stops_at_the_ends_by_itself()
{
    Selection s;
    s.scene(8, std::nullopt, "b");
    s.sent(1, 5, 0);
    s.sent(2, -2, 0);
    CHECK(s.shown(0, 9, 0) == 7);           // 2 back from the end, as the engine will do it
    s.sent(Selection::UNSENT, 5, 0);
    s.sent(Selection::UNSENT, -3, 0);
    CHECK(s.shown(0, 9, 0) == 9);           // not sent yet, they are one message: 2 on
    s.renumber(3);
    s.sent(Selection::UNSENT, -1, 0);
    CHECK(s.shown(0, 9, 0) == 8);
    CHECK(s.moved(90, 10, 0, 100, 0) == 90);
    s.scene(4, std::nullopt, "b");
    s.forget_turns();
    CHECK(s.shown(0, 9, 0) == 4);           // what the engine said last
}

int main()
{
    {
        Pace pace;
        int most = 0;
        for (uint32_t at = 10000; at < 10500; at += 10) most = std::max(most, pace.steps(9, 1e300, at));
        CHECK(most > 9 && most <= 9000);     // however fast the page says it may go
    }
    boot_and_counter();
    merging();
    selection_moves_ahead_and_settles();
    ack_from_another_boot_acknowledges_nothing();
    unacknowledged_deltas_expire();
    clamps();
    each_message_stops_at_the_ends_by_itself();
    if (failures) {
        return 1;
    }
    std::puts("input: ok");
    return 0;
}
