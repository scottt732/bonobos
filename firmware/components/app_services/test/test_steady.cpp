#include <cstdint>
#include <cstdio>
#include "../steady_rule.h"

static int s_failures;

static void check(bool fine, const char *what)
{
    if (!fine) {
        s_failures++;
        printf("Wrong: %s\n", what);
    }
}

static constexpr uint64_t MS = 1000 * STEADY_COUNTS_PER_US;

// A core's tick, every millisecond, while the counter shows something else than the time for a while
struct Tick {
    uint64_t last = 0;
    uint64_t handled = 0;
    uint64_t most_at_once = 0;
    bool went_back = false;

    void see(uint64_t counter)
    {
        const uint64_t now = last ? steady_believe(last, counter, MS) : counter;
        went_back |= now < last;
        last = now;
        const uint64_t ticks = now / MS - handled;
        if (handled) {
            most_at_once = ticks > most_at_once ? ticks : most_at_once;
        }
        handled += ticks;
    }
};

// 100 ms, of which those from 40 to `until` show the time and `off`
static Tick run(int64_t off, int until)
{
    Tick tick;
    for (int ms = 1; ms <= 100; ms++) {
        const uint64_t time = 60000 * MS + ms * MS + 200;
        tick.see(ms >= 40 && ms < until ? time + off : time);
    }
    return tick;
}

static void check_run(int64_t off, int until, const char *what)
{
    const Tick tick = run(off, until);
    const int64_t late = int64_t(60100) - int64_t(tick.handled);
    if (tick.went_back || tick.most_at_once > 2 || late < -1 || late > 1) {
        s_failures++;
        printf("Wrong: %s: back %d, %llu ticks at once, %lld late\n", what, tick.went_back,
               (unsigned long long)tick.most_at_once, (long long)late);
    }
}

int main()
{
    check(steady_judge(1000, 1000 + MS, MS) == STEADY_FINE, "what moved as time did is fine");
    check(steady_judge(1000, 999, MS) == STEADY_BACK, "one less is back");
    check(steady_judge(1000, 1000 + 500 * MS, 500 * MS) == STEADY_FINE, "a tick that was kept waiting for long is fine");
    check(steady_judge(1000, 1000 + 500 * MS, MS) == STEADY_AHEAD, "the same without the wait is ahead");
    check(steady_elapsed(0xFFFFFF00u, 0x68, 360) == 16, "the cycles may start over in between");

    check(steady_is_near(5000 * MS, 5000 * MS - 3) && steady_is_near(5000 * MS, 5000 * MS + 40), "a clock that is read a little early or late is fine");
    check(!steady_is_near(5000 * MS, 4 * MS) && !steady_is_near(5000 * MS, 9000 * MS), "one that is seconds off isn't");
    check(!steady_is_near(0, UINT64_MAX), "nor one that is as far off as can be");

    check_run(0, 0, "nothing wrong");
    check_run(-3000 * int64_t(MS), 41, "back by seconds, for one tick");
    check_run(-3000 * int64_t(MS), 60, "back by seconds, for a while");
    check_run(-3000 * int64_t(MS), 101, "back by seconds, and nobody repairs it");
    check_run(int64_t(1) << 32, 41, "a wrong high word, once");
    check_run(int64_t(1) << 32, 101, "ahead for good");
    check_run(5 * int64_t(MS), 41, "a little ahead, once");
    printf(s_failures ? "steady: %d failed\n" : "steady: ok\n", s_failures);
    return s_failures ? 1 : 0;
}
