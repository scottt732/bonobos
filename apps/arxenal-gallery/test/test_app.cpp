// The app itself, with a stand-in for the device around it
#include <pthread.h>
#include <cstring>
#include "device.hpp"

static std::string s_pictures;
static int failed;

static void check(bool good, const char *what)
{
    if (!good) {
        printf("Wrong: %s\n  the last line: %s\n", what, logged.empty() ? "" : logged.back().c_str());
        failed++;
    }
}
static bool said(const char *part)
{
    for (const std::string &line : logged) {
        if (line.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}
static bool says(const char *part) { return !logged.empty() && logged.back().find(part) != std::string::npos; }

static void run(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i += 20) {
        bos_app.tick();
        sim::run(20);
    }
}
static void picture(const std::string &name)
{
    if (!s_pictures.empty()) {
        sim::save(s_pictures + "/" + name + ".ppm", {0, 0, 465, 465}, true, false);
    }
}
static void choose(const char *title)       // A row of the menu
{
    lv_obj_t *page = lv_obj_create(lv_layer_top());
    s_fill(page);
    lv_obj_t *column = lv_obj_get_child(page, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(column); i++) {
        lv_obj_t *row = lv_obj_get_child(column, static_cast<int32_t>(i));
        if (strcmp(lv_label_get_text(lv_obj_get_child(row, 0)), title) == 0) {
            lv_obj_send_event(row, LV_EVENT_CLICKED, nullptr);
            lv_obj_delete(page);
            return;
        }
    }
    check(false, title);
}

static bool shows(const char *words)            // A label with these words can be seen
{
    std::vector<lv_obj_t *> all = {lv_screen_active()};
    for (size_t i = 0; i < all.size(); i++) {
        if (lv_obj_check_type(all[i], &lv_label_class) && strstr(lv_label_get_text(all[i]), words) && lv_obj_is_visible(all[i])) {
            return true;
        }
        for (uint32_t n = 0; n < lv_obj_get_child_count(all[i]); n++) {
            all.push_back(lv_obj_get_child(all[i], static_cast<int32_t>(n)));
        }
    }
    return false;
}
static bool in_use() { return done_button() != nullptr; }
static int wanted_page() { return settings["page"] + 1; }       // Where the last turn led, once the app has had its turn

// Who has the dial: a page that has nothing for it, one that isn't there yet, and one that uses it
static void who_has_the_dial()
{
    settings["page"] = 17;                      // The battery
    lv_obj_t *screen = lv_obj_create(nullptr);
    lv_screen_load(screen);
    bos_app.open(screen);
    run(400);
    check(says("PAGE battery n=18/195 "), "the battery is there");
    sim::tap(233, 300);
    check(says("battery: not used. It has nothing for the dial") && !in_use() && shows("battery"), "a page that has nothing for the dial isn't used");
    bos_app.turn(1);
    bos_app.tick();
    check(wanted_page() == 19, "and a turn goes on to the next one");
    run(400);
    // A finger that comes up between the turn and the page's first frame is for the page before, however long that takes
    bos_app.turn(2);
    sim::press(233, 300), sim::release();
    check(says("cell_grid: not used. The tap was for the page before it"), "a tap before the page is made isn't for it");
    sim::press(233, 300);
    bos_app.tick();                             // It is made, and nothing is drawn before the next round of LVGL's timers
    check(says("MADE 21"), "the page is made and not drawn");
    lv_obj_t *cover = nullptr;
    for (uint32_t i = 0; i < lv_obj_get_child_count(screen); i++) {
        lv_obj_t *one = lv_obj_get_child(screen, static_cast<int32_t>(i));
        cover = lv_obj_has_flag(one, LV_OBJ_FLAG_CLICKABLE) && lv_obj_get_child_count(one) == 1 && lv_obj_check_type(lv_obj_get_child(one, 0), &lv_label_class) ? one : cover;
    }
    lv_obj_send_event(cover, LV_EVENT_CLICKED, nullptr);
    check(says("icon_button: not used. The tap was for the page before it") && !in_use(), "nor is one before it was drawn");
    sim::down = false;
    run(100);
    sim::now += 1000;                           // Neither is it a question of time
    if (!in_use()) {
        sim::tap(233, 300);
    }
    check(in_use() && shows("or swipe\nfrom a side") && !shows("icon_button"), "what is used has a way out");
    check(said("icon_button: use. The dial is on ") && !said("icon_button: use. The dial is on nothing"), "and the dial is on something");
    picture("in_use");
    bos_app.turn(1);
    bos_app.tick();
    check(wanted_page() == 21, "a turn is for the buttons");
    check(bos_app.back() && !in_use() && shows("icon_button"), "back leaves it, and the button goes");
    bos_app.turn(1);
    bos_app.tick();
    check(wanted_page() == 22, "and the dial goes through the pages again");
    // On every page: either it isn't used, or the dial is on something, also after what it was on is gone
    for (int page = 0; page < PAGES; page++) {
        run(40);
        bos_app.turn(((page + 1 - wanted_page()) % PAGES + PAGES) % PAGES);
        run(100);
        logged.clear();
        sim::tap(233, 372);
        const bool used = in_use();
        check(used != said(": not used. It has nothing for the dial"), "a tap uses a page, or says why not");
        for (int i = 0; i < 6; i++) {
            bos_app.turn(1), bos_app.tick();
            check(!said("turn. The dial is on nothing"), "a turn is never for nothing");
            sim::tap(233, 372);
        }
        for (int i = 0; i < 20 && bos_app.back(); i++) {
        }
        bos_app.turn(1), bos_app.tick();
    }
    bos_app.close();
    lv_screen_load(lv_obj_create(nullptr));
    lv_obj_delete(screen);
}

static void all_of_it()
{
    sim::start(466, 466, s_font);
    lv_obj_t *screen = lv_obj_create(nullptr);
    lv_screen_load(screen);
    bos_app.open(screen);
    run(400);
    check(says("PAGE button n=1/195 "), "the first page is a button");
    picture("looking");
    bos_app.turn(2);
    run(400);
    check(says("PAGE slider n=3/195 "), "two steps on is the slider");
    // The last line before a screen that stands still is all that is left of it, so each step says that it is about to happen
    std::string words;
    size_t bytes = 0;
    for (size_t i = logged.size(); i-- > 0 && logged[i].rfind("PAGE button", 0) != 0;) {
        const std::string word = logged[i].substr(0, logged[i].find(' '));
        words = word + " " + words;
        bytes += logged[i].size() + strlen("I (4294967) arxenal-gallery: \n");
    }
    check(words.find("TURN ") == 0 && words.find("LEAVE MAKE MADE DRAW PAGE ") != std::string::npos, "it says what it is about to do");
    check(bytes < 8192 / 20, "the log that the device keeps has the last twenty pages");
    bos_app.turn(-3);
    run(400);
    check(says(" n=195/195 "), "before the first is the last");
    bos_app.turn(3);
    run(400);
    check(!bos_app.back(), "back closes the app while looking");
    sim::tap(233, 300);                     // Uses it
    check(said("slider: use"), "a tap uses what is shown");
    bos_app.turn(1);
    check(says("TURN +1 at 3 used c"), "the dial's own task only says that it was turned");
    bos_app.tick();
    check(says("held"), "the slider of the example is held");
    picture("using");
    check(bos_app.back() && bos_app.back(), "back lets go, then looks");
    check(says("to looking") || bos_app.back(), "it looks again");
    run(100);
    choose("Skin");
    choose("Charts");
    run(400);
    check(says("PAGE line_chart "), "a group of the menu");
    choose("Try every page");
    for (int i = 0; i < 4000 && !said("The run is over"); i++) {
        run(20);
        if (!logged.empty() && logged.back().find("PAGE ") == 0) {
            const std::string line = logged.back(), name = line.substr(5, line.find(' ', 5) - 5);
            sim::run(300);
            picture(name);
        }
    }
    check(said("The run is over"), "the run ends");
    check(settings["running"] == -1, "a run that ended leaves no trace");
    bos_app.close();
    lv_obj_t *other = lv_obj_create(nullptr);
    lv_screen_load(other);
    lv_obj_delete(screen);
    // As after a crash in the middle of a run
    settings["running"] = 4;
    screen = lv_obj_create(nullptr);
    lv_screen_load(screen);
    bos_app.open(screen);
    check(says(" pages, of Arxenal") && logged[logged.size() - 2].find("ended without a word at switch") != std::string::npos, "it names the page that crashed");
    choose("Try every page");
    run(4000);
    bool left_out = true;
    for (size_t i = logged.size(); i-- > 0 && logged[i].find("A run") == std::string::npos;) {
        left_out &= logged[i].find("PAGE switch ") == std::string::npos;
    }
    check(left_out, "the page that crashed is left out");
    bos_app.turn(1);
    bos_app.tick();
    check(said("ended the run"), "the dial stops a run");
    bos_app.close();
    lv_screen_load(lv_obj_create(nullptr));
    lv_obj_delete(screen);
    who_has_the_dial();
}

int main(int count, char **arguments)
{
    s_font = arguments[1];
    s_pictures = count > 2 ? arguments[2] : "";
    constexpr size_t STACK = 1 << 20;
    static uint8_t *stack = static_cast<uint8_t *>(aligned_alloc(16384, STACK));
    memset(stack, 0xA5, STACK);
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstack(&attributes, stack, STACK);
    pthread_t thread;
    pthread_create(&thread, &attributes, [](void *) -> void * { all_of_it(); return nullptr; }, nullptr);
    pthread_join(thread, nullptr);
    size_t unused = 0;
    while (unused < STACK && stack[unused] == 0xA5) {
        unused++;
    }
    for (const std::string &line : logged) {
        printf("%s\n", line.c_str());
    }
    printf("The stack was %zu bytes deep, on this computer\n", STACK - unused);
    puts(failed ? "FAILED" : "All good");
    return failed != 0;
}
