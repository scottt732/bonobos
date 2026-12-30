#include <cstdio>
#include <vector>
#include "../pull.hpp"

struct Point { int x, y; };

static int s_failures;

// What a finger does, one reading after another. True if the panel opened
static bool pull(std::vector<Point> way, bool allowed = true)
{
    Pull one;
    one.press(way[0].x, way[0].y, allowed);
    for (const Point &p : way) {
        one.move(p.x, p.y);
    }
    return one.release();
}

static void check(bool fine, const char *what)
{
    if (!fine) {
        s_failures++;
        printf("Wrong: %s\n", what);
    }
}

int main()
{
    check(pull({{233, 8}, {234, 60}, {236, 120}, {236, 160}, {236, 160}}), "a slow, long pull opens");
    check(pull({{233, 8}, {234, 40}, {236, 90}}), "a quick, shorter one too");
    check(pull({{233, 40}, {233, 75}}), "one so quick that it is seen only twice too");
    check(pull({{200, 20}, {225, 90}, {250, 180}}), "a slanted one too");
    check(pull({{200, 20}, {225, 55}, {250, 85}}), "also one that goes nearly as far to the side, as a thumb does");
    check(pull({{233, 30}, {233, 60}, {233, 85}, {233, 85}}), "a short one that rests before it is let go too");
    check(!pull({{233, 30}, {233, 45}}), "a quick tap that moves a little doesn't");
    check(!pull({{233, 8}, {233, 35}, {233, 50}, {233, 50}}), "one that has hardly begun doesn't");
    check(!pull({{233, 8}, {233, 90}, {233, 200}, {233, 150}}), "one that is going back up doesn't");
    check(!pull({{233, 8}, {233, 90}, {233, 140}, {233, 40}}), "one that is taken back doesn't");
    check(!pull({{150, 30}, {200, 38}, {260, 52}, {330, 70}}), "a swipe sideways doesn't");
    check(!pull({{150, 30}, {200, 34}, {205, 120}, {205, 220}}), "nor when it goes down after that");
    check(!pull({{233, 8}, {233, 90}, {233, 200}}, false), "not while the app is busy");
    Pull one;
    one.press(233, 8, true);
    check(!one.move(233, 20) && one.move(233, 40), "it follows the finger once it is a pull");
    one.cancel();
    check(!one.move(233, 200) && !one.release(), "and no longer when the panel was closed");
    printf(s_failures ? "pull: %d failed\n" : "pull: ok\n", s_failures);
    return s_failures ? 1 : 0;
}
