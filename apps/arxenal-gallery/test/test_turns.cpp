// Turns the dial and taps, as fast as a hand and faster, on all pages, and looks for work that never ends. On a device that is a screen that
// stands still without a word: LVGL and an assert of LVGL spin there.
//   test_turns <font> [rounds [seed]]
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <random>
#include <sys/time.h>
#include <unistd.h>
#include "device.hpp"

static int s_failed;
static char s_doing[200] = "nothing";

// How long a step may take of the time of this computer's processors, however busy it is with other things. The longest one takes less than one of these seconds, also with the
// sanitizers. Nothing goes by this but that the test fails
constexpr int MOST_SECONDS = 20;

static void too_long(int)
{
    static const char what[] = "Never ends: ";
    (void)!write(1, what, sizeof(what) - 1), (void)!write(1, s_doing, strlen(s_doing)), (void)!write(1, "\n", 1);
    abort();                                    // With where it is, for a debugger
}

[[gnu::format(printf, 1, 2)]] static void doing(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(s_doing, sizeof(s_doing), format, arguments);
    va_end(arguments);
    const itimerval all = {{0, 0}, {MOST_SECONDS, 0}};
    setitimer(ITIMER_PROF, &all, nullptr);
}

static void check(bool good, const char *what)
{
    if (!good) {
        printf("Wrong: %s, at: %s\n  the last line: %s\n", what, s_doing, logged.empty() ? "" : logged.back().c_str());
        s_failed++;
    }
}

// The clock runs on while the app and LVGL work, too, as it does on the device: by one each time somebody asks for it
static bool s_runs;
static uint32_t s_asked;
static uint32_t the_time()
{
    return sim::now + (s_runs ? ++s_asked : 0);
}

static uint32_t s_ticked;
static void until(uint32_t ms)
{
    while (static_cast<int32_t>(ms - sim::now) > 0) {
        sim::now++;
        if (sim::now - s_ticked >= 20) {
            s_ticked = sim::now;
            bos_app.tick();
        }
        lv_timer_handler();
    }
}
static void run(uint32_t ms) { until(sim::now + ms); }

static lv_obj_t *s_screen;
static void open(int page)
{
    settings["page"] = page;
    s_screen = lv_obj_create(nullptr);
    lv_screen_load(s_screen);
    bos_app.open(s_screen);
}
static void close()
{
    bos_app.close();
    lv_obj_t *old = std::exchange(s_screen, lv_obj_create(nullptr));
    lv_screen_load(s_screen);
    lv_obj_delete(old);
}

// What a person did before the screen stood still, at the milliseconds of the log of the device
static void as_it_was()
{
    struct Turn {
        uint32_t at;
        int by;
    };
    static constexpr Turn TURNS[] = {
        {258450, 1}, {258710, -1}, {259273, -1}, {259347, -1}, {259788, -1}, {259876, -1}, {259941, -1}, {260008, -1}, {260443, -1}, {260558, -1}, {260640, -1},
        {261638, 1}, {261726, 1}, {263071, 1}, {263215, 1},
    };
    const uint32_t off = sim::now - 257167;
    logged.clear();
    open(27);
    until(257220 + off);
    for (const Turn &one : TURNS) {
        until(one.at + off);
        doing("the turn at %u", one.at);
        bos_app.turn(one.by);
    }
    run(1000);
    std::string pages;
    for (const std::string &line : logged) {
        if (line.rfind("PAGE ", 0) == 0) {
            pages += line.substr(5, line.find(' ', 5) - 4);
        }
    }
    // Here it is quicker than the device, so it also stops at those that it passed over there
    check(pages.find("dial_endless dial_marks dial_endless ") == 0 && pages.find("fader ") != std::string::npos && pages.find("icon_button segmented checkbox ") != std::string::npos, "it gets past the page where it stood still");
    close();
}

// One page: turned past, used, turned, tapped, and left while something of it still goes on
static void one_page(int page, std::minstd_rand &any)
{
    const auto up_to = [&](int most) { return static_cast<int>(any() % static_cast<unsigned>(most)); };
    const int all = PAGES;
    doing("page %d: there", page);
    run(100);                                   // The turns before it have led somewhere
    bos_app.turn(((page - settings["page"]) % all + all) % all);
    run(static_cast<uint32_t>(20 + up_to(80)));
    check(settings["page"] == page, "the page that was asked for is there");
    const std::string name = std::to_string(page) + " " + (logged.empty() ? "" : logged.back().substr(0, 60));
    doing("page %s: a tap uses it", name.c_str());
    sim::tap(233, 300);
    for (int i = 0; i < 24; i++) {
        const int what = up_to(10), by = (up_to(2) ? 1 : -1) * (up_to(6) ? 1 : 1 + up_to(40));
        if (what < 6) {
            doing("page %s: step %d, turned by %d", name.c_str(), i, by);
            bos_app.turn(by);
            run(static_cast<uint32_t>(up_to(3) ? up_to(60) : up_to(400)));
        } else if (what < 9) {
            const int x = up_to(466), y = 52 + up_to(414);
            doing("page %s: step %d, tapped at %d, %d", name.c_str(), i, x, y);
            sim::press(x, y);
            if (!up_to(3)) {
                bos_app.turn(by);               // While the finger is down
            }
            sim::release();
        } else {
            doing("page %s: step %d, back", name.c_str(), i);
            bos_app.back();
        }
        logged.clear();
    }
    // Back until it looks again, which an app of the kit always comes to
    for (int i = 0; bos_app.back(); i++) {
        doing("page %s: back %d", name.c_str(), i);
        if (i > 20) {
            check(false, "back leads out of the page");
            break;
        }
    }
    // On, twice before the app has a turn of its own, and back again
    doing("page %s: left", name.c_str());
    bos_app.turn(1), bos_app.turn(1);
    run(static_cast<uint32_t>(up_to(60)));
    bos_app.turn(-1);
    run(static_cast<uint32_t>(up_to(60)));
}

int main(int count, char **arguments)
{
    s_font = arguments[1];
    const int rounds = count > 2 ? atoi(arguments[2]) : 1;
    const unsigned seed = count > 3 ? static_cast<unsigned>(atoi(arguments[3])) : 1;
    signal(SIGPROF, too_long);
    doing("the start");
    sim::start(466, 466, s_font);
    lv_tick_set_cb(the_time);
    lv_display_set_buffers(sim::display, sim::buffer.data(), nullptr, 466 * 2 * 50, LV_DISPLAY_RENDER_MODE_PARTIAL);        // In parts of 50 lines, as there
    for (const bool runs : {false, true}) {
        s_runs = runs;
        as_it_was();
    }
    std::minstd_rand any(seed);
    for (int i = 0; i < rounds; i++) {
        s_runs = i % 2;
        settings["skin"] = i % 7;
        open(0);
        run(100);
        for (int page = 0; page < PAGES; page++) {
            one_page(page, any);
        }
        doing("the end of round %d", i);
        close();
    }
    printf("%d rounds of all pages from seed %u\n", rounds, seed);
    puts(s_failed ? "FAILED" : "All of it ends");
    return s_failed != 0;
}
