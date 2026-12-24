#include <cstdio>
#include <vector>
#include "../include/two_fingers.hpp"

using What = TwoFingers::What;
struct Reading {
    uint32_t at;
    std::vector<TwoFingers::Finger> fingers;
};

static int s_failures;
static constexpr uint32_t LONG_AGO = 60000;

static void check(bool fine, const char *what)
{
    if (!fine) {
        s_failures++;
        printf("Wrong: %s\n", what);
    }
}

// All that comes of a touch. dial: when it moved last, if it did
static std::vector<What> all(const std::vector<Reading> &readings, uint32_t start = 0, int64_t dial = -int64_t{LONG_AGO})
{
    TwoFingers two;
    std::vector<What> found;
    for (const Reading &r : readings) {
        const bool turned = int64_t{r.at} >= dial;
        const uint32_t since = turned ? static_cast<uint32_t>(r.at - dial) : LONG_AGO;
        const What what = two.read(r.fingers.data(), static_cast<int>(r.fingers.size()), start + r.at, since);
        if (what != What::Nothing) {
            found.push_back(what);
        }
    }
    return found;
}

static bool is(const std::vector<What> &found, What what) { return found == std::vector<What>{what}; }

// Both land at once and move by this much, in four steps
static std::vector<Reading> way(int ax, int ay, int bx, int by, uint32_t step = 30)
{
    std::vector<Reading> out;
    for (int i = 0; i <= 4; i++) {
        out.push_back({i * step, {{0, 150 + ax * i / 4, 230 + ay * i / 4}, {1, 310 + bx * i / 4, 230 + by * i / 4}}});
    }
    out.push_back({5 * step, {}});
    return out;
}

static void taps()
{
    const std::vector<Reading> tap = {
        {0, {{0, 150, 230}}}, {40, {{0, 152, 231}, {1, 310, 240}}}, {120, {{1, 311, 240}}}, {160, {}},
    };
    check(is(all(tap), What::Tap), "one after the other, and up one after the other, is a tap");
    check(is(all(tap, UINT32_MAX - 60), What::Tap), "also while the clock starts again at 0");
    check(is(all({{0, {{0, 150, 230}, {1, 310, 240}}}, {60, {{1, 310, 240}}}, {70, {{1, 310, 240}}}, {80, {{1, 311, 240}}},
                  {90, {}}}), What::Tap), "the last finger is read more than once");
    check(is(all({{0, {{0, 150, 230}, {1, 310, 240}}}, {90, {}}}), What::Tap), "both at once too");
    check(is(all({{0, {{0, 150, 230}}}, {150, {{0, 150, 230}, {1, 310, 240}}}, {350, {}}}), What::Tap), "just in time");
    check(all({{0, {{0, 150, 230}}}, {151, {{0, 150, 230}, {1, 310, 240}}}, {200, {}}}).empty(), "the second is late");
    check(all({{0, {{0, 150, 230}, {1, 310, 240}}}, {351, {}}}).empty(), "held too long");
    check(all({{0, {{0, 150, 230}}}, {90, {}}}).empty(), "one finger is nothing");
    check(all(way(25, 0, 0, 0)).empty(), "one of them moved");
    check(all(way(0, 25, 0, 25)).empty(), "both moved down a little");
    check(is(all(way(24, 0, 0, -24)), What::Tap), "a little unrest is fine");
    check(all({{0, {{0, 150, 230}, {1, 310, 230}}}, {40, {{0, 190, 230}, {1, 310, 230}}},
               {80, {{0, 150, 230}, {1, 310, 230}}}, {120, {}}}).empty(), "there and back is no tap");
}

static void swipes()
{
    check(is(all(way(-80, 0, -80, 0)), What::Left), "both to the left, once");
    check(is(all(way(80, 10, 70, -10)), What::Right), "both to the right");
    check(is(all(way(-300, 0, -300, 0)), What::Left), "a long one still counts once");
    check(is(all(way(-90, 0, -30, 0)), What::Left), "60 on average is enough");
    check(all(way(-80, 0, -30, 0)).empty(), "less is not");
    check(all(way(-140, 0, 0, 0)).empty(), "one that rests while the other moves is no swipe");
    check(all(way(80, 0, -80, 0)).empty(), "a pinch is nothing yet");
    check(all(way(-80, 0, 80, 0)).empty(), "nor is the other way");
    check(all(way(70, 90, 70, 90)).empty(), "more down than across");
    check(all(way(70, 90, 70, -90)).empty(), "a turn of the hand isn't across");
    check(is(all(way(-80, 0, -80, 0, 200)), What::Left), "a slow one counts");
    check(is(all({{0, {{0, 150, 230}}}, {600, {{0, 150, 230}, {1, 310, 230}}}, {700, {{0, 70, 230}, {1, 230, 230}}}, {800, {}}}),
             What::Left), "one finger may wait for the other");
    check(is(all({{0, {{0, 230, 230}, {1, 310, 230}}}, {60, {{0, 150, 230}, {1, 230, 230}}}, {90, {{1, 260, 230}}},
                  {120, {{1, 380, 230}}}, {150, {}}}), What::Left), "what the last finger does after that is nothing");
    check(all({{0, {{0, 250, 230}}}, {60, {{0, 230, 230}}}, {90, {{0, 230, 230}, {1, 310, 230}}},
               {150, {{0, 180, 230}, {1, 260, 230}}}, {200, {}}}).empty(), "what it moved before the second one came doesn't count");
    check(all({{0, {{0, 230, 230}, {1, 310, 230}}}, {60, {{0, 180, 230}, {1, 260, 230}}}, {90, {{1, 200, 230}}}, {120, {}}})
              .empty(), "nor what one does alone");
    check(all({{0, {{0, 230, 230}}}, {60, {{0, 180, 230}}}, {90, {{0, 150, 230}, {1, 310, 230}}},
               {150, {{0, 60, 230}, {1, 220, 230}}}, {200, {}}}).empty(), "the first one was already swiping");
}

static void accidents()
{
    check(all({{0, {{0, 20, 230}, {1, 310, 230}}}, {90, {}}}).empty(), "one lies at the rim");
    check(all({{0, {{0, 150, 230}}}, {40, {{0, 150, 230}, {1, 90, 90}}}, {90, {}}}).empty(), "the rim is round");
    check(is(all({{0, {{0, 40, 233}, {1, 426, 233}}}, {90, {}}}), What::Tap), "40 from it is fine");
    check(all({{0, {{0, 39, 233}, {1, 310, 233}}}, {90, {}}}).empty(), "39 isn't");
    const std::vector<Reading> tap = {{400, {{0, 150, 230}, {1, 310, 230}}}, {500, {}}};
    check(is(all(tap, 0, 100), What::Tap), "the dial rested for 300 ms");
    check(all(tap, 0, 101).empty(), "it moved just before");
    check(all(tap, 0, 450).empty(), "it moved during the tap");
    check(all({{0, {{0, 230, 230}, {1, 310, 230}}}, {900, {{0, 150, 230}, {1, 230, 230}}}, {950, {}}}, 0, 200).empty(),
          "it moved during the swipe, also if no reading came for long");
    check(all({{0, {{0, 150, 230}, {1, 310, 230}}}, {40, {{0, 150, 230}}}, {80, {{0, 150, 230}, {1, 310, 230}}}, {120, {}}})
              .empty(), "one that comes back is a third touch");
    check(all({{0, {{0, 150, 230}, {1, 310, 230}}}, {40, {{0, 150, 230}}}, {80, {{0, 150, 230}, {2, 310, 230}}}, {120, {}}})
              .empty(), "so is another one");
    check(all({{0, {{0, 150, 230}, {1, 310, 230}, {2, 230, 300}}}, {90, {}}}).empty(), "three fingers are nothing");
}

static void holding()
{
    TwoFingers two;
    const TwoFingers::Finger both[] = {{0, 150, 230}, {1, 310, 230}};
    const auto read = [&two](const TwoFingers::Finger *f, int n, uint32_t now) { return two.read(f, n, now, LONG_AGO); };
    read(both, 1, 0);
    check(!two.holds(), "one finger is LVGL's");
    read(both, 2, 40);
    check(two.holds(), "two are not");
    read(both + 1, 1, 80);
    check(two.holds(), "nor is the one that is left");
    check(read(both, 0, 100) == What::Tap && !two.holds(), "until all are up");
    check(read(both, 0, 120) == What::Nothing, "it is said once");
    read(both, 1, 200);
    read(both + 1, 1, 220);
    check(!two.holds(), "one finger in place of another is one finger");
    read(both, 0, 300);
    read(both, 2, 400);
    check(read(both, 0, 450) == What::Tap, "and the next touch starts anew");
    const TwoFingers::Finger rim[] = {{0, 5, 230}, {1, 310, 230}};
    read(rim, 2, 500);
    check(two.holds(), "two that mean nothing are kept from LVGL as well");
}

int main()
{
    taps();
    swipes();
    accidents();
    holding();
    printf(s_failures ? "two_fingers: %d failed\n" : "two_fingers: ok\n", s_failures);
    return s_failures ? 1 : 0;
}
