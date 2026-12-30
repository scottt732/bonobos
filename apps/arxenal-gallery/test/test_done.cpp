// The button that leaves a page that is used: where it is on all pages, and that nothing is held after it, whatever the page was in the middle of
#include <algorithm>
#include <cstring>
#include "device.hpp"

static int s_failed;
static std::string s_doing;
static lv_obj_t *s_screen;

static void check(bool good, const std::string &what)
{
    if (!good) {
        printf("Wrong: %s, at: %s\n  the last line: %s\n", what.c_str(), s_doing.c_str(), logged.empty() ? "" : logged.back().c_str());
        s_failed++;
    }
}
static bool said(const char *part)
{
    return std::any_of(logged.begin(), logged.end(), [&](const std::string &line) { return line.find(part) != std::string::npos; });
}
static void run(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i += 20) {
        bos_app.tick();
        sim::run(20);
    }
}
static void open()
{
    s_screen = lv_obj_create(nullptr);
    lv_screen_load(s_screen);
    bos_app.open(s_screen);
    run(100);
}
static void close()
{
    bos_app.close();
    lv_screen_load(lv_obj_create(nullptr));
    lv_obj_delete(s_screen);
}
static lv_obj_t *root() { return lv_obj_get_child(s_screen, 0); }
static arx::Stage &stage() { return *arx::Stage::of(root()); }
static lv_area_t area_of(lv_obj_t *obj)
{
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    return area;
}
static bool meet(const lv_area_t &a, const lv_area_t &b) { return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2; }

// All that is on the page, also what is over others there
static std::vector<arx::Component *> components()
{
    std::vector<arx::Component *> found;
    std::vector<lv_obj_t *> all = {root()};
    for (size_t i = 0; i < all.size(); i++) {
        if (lv_obj_has_flag(all[i], LV_OBJ_FLAG_HIDDEN)) {
            continue;
        }
        if (arx::Component *one = arx::Component::of(all[i])) {
            found.push_back(one);
        }
        for (uint32_t n = 0; n < lv_obj_get_child_count(all[i]); n++) {
            all.push_back(lv_obj_get_child(all[i], static_cast<int32_t>(n)));
        }
    }
    return found;
}
static bool can_scroll(lv_obj_t *obj)          // What it is in can bring it onto the page
{
    for (lv_obj_t *in = lv_obj_get_parent(obj); in && in != root(); in = lv_obj_get_parent(in)) {
        if (lv_obj_has_flag(in, LV_OBJ_FLAG_SCROLLABLE)) {
            return true;
        }
    }
    return false;
}

// A page that is used is `what`, and nothing of it is under the button or can't be reached
static void nothing_is_covered(const std::string &what)
{
    lv_obj_update_layout(s_screen);
    const lv_area_t page = area_of(root()), below = area_of(strip()), button = area_of(done_button()->obj());
    check(!meet(page, below) && !lv_obj_has_flag(root(), LV_OBJ_FLAG_OVERFLOW_VISIBLE), what + ": the page ends above the button");
    for (arx::Component *one : components()) {
        const lv_area_t area = area_of(one->obj());
        lv_area_t seen = area;                  // LVGL draws and touches nothing outside the page
        seen.y2 = LV_MIN(seen.y2, page.y2);
        if (seen.y2 >= seen.y1) {
            check(!meet(seen, button), what + ": the button is over " + one->id());
        }
        check((area.y1 >= page.y1 && area.y2 <= page.y2) || can_scroll(one->obj()), what + ": " + one->id() + " goes on under the button, and can't be scrolled: " + std::to_string(area.y1) + " to " + std::to_string(area.y2));
    }
}

static bool in_circle(int x, int y)
{
    const int dx = 2 * x + 1 - BOS_SCREEN, dy = 2 * y + 1 - BOS_SCREEN;
    return dx * dx + dy * dy <= BOS_SCREEN * BOS_SCREEN;
}
static void can_be_reached()
{
    const lv_area_t button = area_of(done_button()->obj());
    const int least = arx::Metrics::of(BOS_SCREEN, BOS_SCREEN, true).control[0];
    check(lv_area_get_height(&button) >= least && lv_area_get_width(&button) >= least, "it is large enough for a finger");
    check(in_circle(button.x1, button.y1) && in_circle(button.x2, button.y1) && in_circle(button.x1, button.y2) && in_circle(button.x2, button.y2), "all of it is on the round screen: " + std::to_string(button.x1) + " to " + std::to_string(button.x2) + ", " + std::to_string(button.y1) + " to " + std::to_string(button.y2));
    lv_obj_t *row = lv_obj_get_child(strip(), 0);
    if (lv_obj_get_child_count(row) > 1) {
        const lv_area_t hint = area_of(lv_obj_get_child(row, 1));
        check(in_circle(hint.x1, hint.y1) && in_circle(hint.x2, hint.y1) && in_circle(hint.x1, hint.y2) && in_circle(hint.x2, hint.y2) && !meet(hint, button), "and so is the hint");
    }
}
static bool hints() { return strip() && lv_obj_get_child_count(lv_obj_get_child(strip(), 0)) > 1; }

static void go_to(int page)
{
    bos_app.turn(((page - settings["page"]) % PAGES + PAGES) % PAGES);
    run(100);
    check(settings["page"] == page, "the page is there");
}
static void go_to(const char *name)
{
    for (int i = 0; i < PAGES; i++) {
        logged.clear();
        go_to((settings["page"] + 1) % PAGES);
        if (said((std::string("PAGE ") + name + " n=").c_str())) {
            s_doing = name;
            return;
        }
    }
    check(false, std::string("there is a page ") + name);
}
static bool use()
{
    sim::tap(233, 300);
    run(400);
    return done_button() != nullptr;
}
static void tap_done()
{
    const lv_area_t at = area_of(done_button()->obj());
    sim::tap((at.x1 + at.x2) / 2, (at.y1 + at.y2) / 2);
}
static arx::Component *labelled(const char *label)
{
    for (arx::Component *one : components()) {
        if (one->label() == label) {
            return one;
        }
    }
    check(false, std::string("there is ") + label);
    return components().front();
}
static lv_point_t middle_of(arx::Component *one)
{
    const lv_area_t area = area_of(one->obj());
    const arx::Box stop = one->stop_box(0);
    return {area.x1 + stop.x + stop.w / 2, area.y1 + stop.cy()};
}

// One tap has left: nothing is held, and the dial turns the pages
static void has_left()
{
    check(!done_button(), "one tap leaves");
    check(!stage().held(), "the dial holds nothing");
    run(100);
    check(!stage().back(), "nothing is open that wasn't when the page was made, or it was made anew");
    const int page = settings["page"];
    bos_app.turn(1);
    run(100);
    check(settings["page"] == (page + 1) % PAGES, "a turn goes to the next page");
}

static void every_page()
{
    int used = 0;
    settings["page"] = 0;
    open();
    for (int page = 0; page < PAGES; page++) {
        s_doing = "page " + std::to_string(page + 1);
        go_to(page);
        if (!use()) {
            continue;
        }
        used++;
        nothing_is_covered("used");
        can_be_reached();
        // Also with what a press opens: lists, keyboards, notices
        for (int i = 0; i < 4 && done_button(); i++) {
            stage().press();
            run(400);
            nothing_is_covered("pressed " + std::to_string(i + 1));
            bos_app.turn(1);
            run(400);
            if (done_button()) {
                nothing_is_covered("turned " + std::to_string(i + 1));
            }
        }
        if (done_button()) {
            tap_done();
        }
        check(!done_button() && !stage().held(), "one tap leaves, and the dial holds nothing");
        run(60);
        const lv_area_t whole = area_of(root());
        check(whole.y2 == BOS_SCREEN - 1, "the page has the whole screen again");
    }
    printf("%d of %d pages can be used, and the button covers nothing on them\n", used, PAGES);
    check(used == 141, "as many pages are used as there are with something for the dial");
    close();
}

// A page that was only looked at while it was used is as it was before
static void as_before()
{
    static constexpr const char *THESE[] = {"slider", "dial", "switch", "wheel", "ipv4_field", "fader", "form", "card", "segmented", "stepper", "color_field", "nobody_knows"};
    settings["page"] = 0;
    open();
    for (const char *name : THESE) {
        go_to(name);
        std::vector<std::pair<std::string, lv_area_t>> before;
        for (arx::Component *one : components()) {
            before.emplace_back(one->id(), area_of(one->obj()));
        }
        check(use(), "it is used");
        tap_done();
        run(400);
        lv_obj_update_layout(s_screen);
        const auto after = components();
        check(after.size() == before.size(), "the same is on it");
        for (size_t i = 0; i < LV_MIN(after.size(), before.size()); i++) {
            const lv_area_t now = area_of(after[i]->obj()), was = before[i].second;
            // The kit's columns keep the gaps they were made with, which are 2 pixels smaller
            const bool same = LV_ABS(now.x1 - was.x1) <= 2 && LV_ABS(now.y1 - was.y1) <= 2 && LV_ABS(now.x2 - was.x2) <= 2 && LV_ABS(now.y2 - was.y2) <= 2;
            check(same, before[i].first + " is where it was");
        }
    }
    close();
}

static void kinds_of_pages()
{
    settings["page"] = 0;
    open();
    go_to("dial");                              // One control, which the dial holds
    check(use(), "it is used");
    bos_app.turn(1);
    bos_app.tick();
    check(stage().held(), "the dial is on its value");
    tap_done();
    has_left();

    go_to("form");                              // Several, and the dial is on one in between
    check(use(), "it is used");
    stage().turn_to(labelled("Level"), 0);
    stage().press();
    check(stage().held(), "one of several is held");
    tap_done();
    has_left();

    go_to("nobody_knows");                      // It scrolls, and has been scrolled to its end
    check(use(), "it is used");
    for (int i = 0; i < 12; i++) {
        bos_app.turn(1);
        run(100);
    }
    arx::Page *page = arx::page_around(stage().focused()->obj());
    check(page && lv_obj_get_scroll_y(page->obj()) > 0, "it has scrolled");
    nothing_is_covered("scrolled");
    tap_done();
    has_left();

    go_to("select");                            // An open list
    check(use(), "it is used");
    arx::Component *select = stage().focused();
    stage().press();
    run(400);
    check(!stage().on_top(*select), "its list is over it");
    nothing_is_covered("with its list");
    tap_done();
    check(!done_button() && stage().on_top(*stage().focused()), "the list has gone with it");
    has_left();

    go_to("dialog");                            // One that was open from the start
    check(use(), "it is used");
    tap_done();
    run(100);
    check(use(), "it can be used again");       // Though leaving has closed the dialog, which was all there was
    tap_done();
    run(100);
    bos_app.turn(1);
    run(100);

    go_to("text_field_keys");                   // Its keyboard is open, in the middle of a word
    check(use(), "it is used");
    stage().press();
    run(100);
    nothing_is_covered("with its keyboard");
    tap_done();
    check(!done_button() && !stage().held(), "one tap leaves the field, too");
    has_left();

    go_to("ipv4_field");                        // One part of a field is being changed
    check(use(), "it is used");
    if (!stage().held()) {
        stage().press();
    }
    bos_app.turn(1);
    bos_app.tick();
    check(stage().held(), "a part of it is held");
    tap_done();
    has_left();
    close();
}

// LVGL gets one finger from this device. If it ever gets more, one that is on a control when another taps the button has nothing in its hand any more
static void with_another_finger()
{
    static lv_point_t at;
    static bool down;
    lv_indev_t *other = lv_indev_create();
    lv_indev_set_type(other, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(other, [](lv_indev_t *, lv_indev_data_t *data) {
        data->point = at;
        data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    settings["page"] = 0;
    open();
    go_to("slider");
    check(use(), "it is used");
    at = middle_of(labelled("Volume")), down = true;
    run(60);
    at.x += 40;
    run(60);
    tap_done();
    run(400);
    check(!done_button() && !stage().held(), "it leaves while a finger drags");
    const std::vector<uint16_t> before = sim::pixels;
    at.x -= 100;
    run(400);
    check(sim::pixels == before, "that finger changes nothing any more");
    down = false;
    run(400);
    check(!done_button() && sim::pixels == before, "nor does it when it lifts");
    has_left();
    lv_indev_delete(other);
    close();
}

static void the_hint()
{
    s_doing = "the hint";
    for (const bool by_button : {true, false}) {
        settings["page"] = 2;
        open();
        check(use() && hints(), "the first time it says that a swipe leaves as well");
        sim::now += 600000;
        run(400);
        check(hints(), "however long that takes");
        if (by_button) {
            tap_done();
        } else {
            for (int i = 0; i < 3 && done_button(); i++) {
                check(bos_app.back(), "a swipe leaves as before");
            }
        }
        check(!done_button(), "it was left");
        run(100);
        check(use() && !hints(), "who has left once knows how");
        // Beside the button, where there is nothing else
        sim::tap(233 + 80, 445);
        check(!done_button(), "a finger that misses it by a bit leaves as well");
        close();
    }
    for (int skin = 0; skin < arx::Skins::COUNT; skin++) {
        s_doing = arx::Skins::at(skin).name;
        settings["skin"] = skin;
        open();
        check(use() && hints(), "it is used");
        nothing_is_covered("with the hint");
        can_be_reached();
        tap_done();
        run(100);
        check(use(), "it is used again");
        can_be_reached();
        close();
    }
    settings["skin"] = 0;
}

int main(int, char **arguments)
{
    s_font = arguments[1];
    sim::start(BOS_SCREEN, BOS_SCREEN, s_font);
    every_page();
    as_before();
    kinds_of_pages();
    with_another_finger();
    the_hint();
    puts(s_failed ? "FAILED" : "One tap leaves every page");
    return s_failed != 0;
}
