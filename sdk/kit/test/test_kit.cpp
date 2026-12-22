// What the kit does, on a pretend device: run.sh
#include <cmath>
#include <map>
#include "kit/controls.hpp"
#include "kit/values.hpp"
#include "sim.hpp"

using namespace kit;

static int failures, checks;
static const char *part = "";
static const Fonts *fonts;

#define CHECK(what)                                                                                                    \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(what)) {                                                                                                 \
            failures++;                                                                                                \
            printf("%s, line %d: %s\n", part, __LINE__, #what);                                                        \
        }                                                                                                              \
    } while (0)

// A screen with a stage, gone at the end of the test
struct Screen {
    lv_obj_t *root;
    Ref<Stage> stage;
    explicit Screen(const Skin &skin = graphite(), int width = 466, int height = 466, bool round = true)
    {
        lv_obj_t *old = lv_screen_active();
        root = lv_obj_create(nullptr);
        lv_screen_load(root);
        lv_obj_delete(old);
        stage = Stage::create(root, {skin, Metrics::of(width, height, round), *fonts, {}});
    }
    lv_obj_t *column()
    {
        lv_obj_t *in = in_a_column(root);
        lv_obj_set_width(in, 354);
        lv_obj_center(in);
        return in;
    }
    Registry &registry() { return stage->registry(); }
    Affordance find(const std::string &id)
    {
        for (const Affordance &one : registry().list()) {
            if (one.id == id) {
                return one;
            }
        }
        return {};
    }
};

static lv_point_t middle(const Component &one, int stop = 0)
{
    lv_obj_update_layout(one.obj());
    lv_area_t area;
    lv_obj_get_coords(one.obj(), &area);
    const Box box = one.stop_box(stop);
    return {area.x1 + box.cx(), area.y1 + box.cy()};
}

static void tap(const Component &one, int stop = 0)
{
    const lv_point_t at = middle(one, stop);
    sim::tap(at.x, at.y);
}

static void skins()
{
    for (int i = 0; i < Skins::COUNT; i++) {
        const char *hard = hard_to_read(Skins::at(i));
        if (hard) {
            printf("%s: %s\n", Skins::at(i).name, hard);
        }
        CHECK(!hard);
    }
}

// The mark used to vanish when only the part of it beyond the component was drawn again
static void focus_mark_survives_partial_drawing()
{
    Screen screen;
    const auto one = button(screen.column(), {.label = "Start", .width = FILL});
    screen.stage->turn_to(one.get(), 0);
    sim::run(200);
    const std::vector<uint16_t> whole = sim::pixels;
    lv_area_t area;
    lv_obj_get_coords(one->obj(), &area);
    for (const int low : {-8, -4, -1, 6}) {
        area = {200, area.y1 - 20, 260, area.y1 + low};
        lv_obj_invalidate_area(screen.root, &area);
        sim::run(50);
        CHECK(sim::pixels == whole);
        lv_obj_get_coords(one->obj(), &area);
    }
}

static void text()
{
    const Face &face = fonts->text;
    CHECK(text_width(face, "Volume") > 40);
    CHECK(fit_text(face, "Volume", 1000) == "Volume");
    const std::string cut = fit_text(face, "A label that is much too long", 120);
    CHECK(cut.size() < 29 && text_width(face, cut) <= 120);
    const auto lines = wrap_text(face, "One two three four five six seven eight nine ten", 160, 2);
    CHECK(lines.size() == 2);
    for (const std::string &line : lines) {
        CHECK(text_width(face, line) <= 160);
    }
    size_t at = 0;
    CHECK(next_letter("\xC3\xA9", 2, at) == 0xE9 && at == 2);
    at = 0;
    CHECK(next_letter("\xC3", 1, at) == 0xFFFD && at == 1);
    CHECK(number_text(21.5f, 0.5f, "\xC2\xB0") == "21.5\xC2\xB0");
    CHECK(number_text(21, 1) == "21");
    CHECK(make_id("Living room") == "living-room");
    CHECK(make_id("\xC3\xA9") == "");
}

static void touch_and_dial()
{
    Screen screen;
    lv_obj_t *in = screen.column();
    int presses = 0;
    bool lit = false;
    float volume = 0;
    int day = -1;
    const auto go = button(in, {.label = "Go", .on_press = [&] { presses++; }});
    const auto light = toggle(in, {.label = "Light", .on_change = [&](bool on) { lit = on; }});
    const auto loud = slider(in, {.label = "Volume", .value = 40, .on_change = [&](float value) { volume = value; }});
    const auto days = segmented(in, {.label = "Period", .choices = {{"", "Day"}, {"", "Week"}, {"", "Month"}}, .on_change = [&](int i) { day = i; }});
    Stage &stage = *screen.stage;

    tap(*go);
    CHECK(presses == 1 && stage.focused() == go.get() && !stage.shows_focus());
    tap(*light);
    CHECK(lit && light->on());
    sim::tap(233, 20);          // Beside everything, and no mark to be seen: nothing
    CHECK(lit);
    stage.turn(1);
    CHECK(stage.focused() == loud.get() && !stage.held() && stage.shows_focus());
    sim::tap(233, 20);          // Now the mark says what a tap is for
    CHECK(stage.held());
    stage.turn(3);
    CHECK(volume == 43);
    sim::tap(233, 20);
    CHECK(!stage.held());
    stage.turn(1);
    CHECK(stage.focused() == days.get() && stage.focused_stop() == 0);
    stage.turn(2);
    stage.press();
    CHECK(day == 2 && days->chosen() == 2);
    stage.turn(5);              // The end
    CHECK(stage.focused_stop() == 2);
    tap(*days, 1);
    CHECK(day == 1);

    stage.focus(loud.get(), 0, true);
    CHECK(stage.back() && !stage.held());
    CHECK(!stage.back());
    stage.focus(loud.get(), 0, true);
    sim::run(7000);
    CHECK(stage.held());
    stage.turn(1);
    sim::run(7000);
    CHECK(stage.held());
    sim::run(1500);
    CHECK(!stage.held());

    const lv_point_t at = middle(*loud);
    sim::drag(at.x, at.y + 15, 60, 0);
    CHECK(volume > 55 && volume < 80);
    const int before = presses;
    go->set_enabled(false);
    tap(*go);
    CHECK(presses == before);
    go->set_enabled(true);
    go->set_loading(true);
    tap(*go);
    CHECK(presses == before);
}

static void one_value_needs_no_press()
{
    Screen screen;
    float value = 0;
    const auto heat = dial(screen.root, {.label = "Heat", .value = 20, .min = 5, .max = 30, .step = 0.5, .on_change = [&](float now) { value = now; }});
    screen.stage->turn(2);
    CHECK(value == 21);
    sim::run(9000);
    CHECK(screen.stage->held());
    CHECK(!screen.stage->back());       // There is nothing to let go for
    lv_obj_center(heat->obj());
    lv_obj_update_layout(screen.root);
    // Along the arc on the left
    sim::press(60, 233);
    for (int i = 0; i < 12; i++) {
        sim::finger = {circle_x(233, 180, 270 + static_cast<float>(i) * 5), circle_y(233, 180, 270 + static_cast<float>(i) * 5)};
        sim::run(20);
    }
    sim::release();
    CHECK(value > 13 && value < 17);
}

static void ranges()
{
    Screen screen;
    lv_obj_t *in = screen.column();
    float low = 0, high = 0;
    const auto comfort = range_slider(in, {.label = "Comfort", .low = 19, .high = 23, .min = 10, .max = 30, .on_change = [&](float a, float b) { low = a, high = b; }});
    const auto count = number(in, {.label = "Servings", .value = 4, .min = 1, .max = 6});
    const auto stars = rating(in, {.label = "Stars", .value = 2});
    Stage &stage = *screen.stage;
    stage.press();
    CHECK(stage.focused() == comfort.get());
    stage.press();
    stage.turn(-2);
    CHECK(low == 17 && high == 23);
    stage.press();
    stage.turn(1);
    CHECK(low == 17 && high == 24);
    stage.press();
    CHECK(!stage.held());
    comfort->set(28, 12);
    CHECK(comfort->low() == 28 && comfort->high() == 28);

    lv_obj_update_layout(screen.root);
    lv_area_t area;
    lv_obj_get_coords(count->obj(), &area);
    sim::tap(area.x2 - 20, (area.y1 + area.y2) / 2);
    CHECK(count->value() == 5);
    count->nudge(9);
    CHECK(count->value() == 6);
    lv_obj_get_coords(stars->obj(), &area);
    sim::tap(area.x2 - 10, (area.y1 + area.y2) / 2);
    CHECK(stars->value() == 5);
}

static void semantics()
{
    Screen screen;
    lv_obj_t *in = screen.column();
    int presses = 0, told = 0;
    const auto go = button(in, {.label = "Go", .primary = true, .on_press = [&] { presses++; }});
    const auto light = toggle(in, {.label = "Light"});
    const auto loud = slider(in, {.label = "Volume", .value = 40, .step = 5, .unit = "%"});
    const auto days = segmented(in, {.label = "Period", .choices = {{"", "Day"}, {"", "Week"}}});
    const auto again = button(in, {.label = "Go"});
    screen.registry().on_change([&] { told++; });
    sim::run(20);
    CHECK(screen.registry().list().size() == 5);
    CHECK(again->id() == "go-2");
    CHECK(screen.find("go").primary && screen.find("go").kind == Kind::Action);
    const Affordance range = screen.find("volume");
    CHECK(range.kind == Kind::Range && range.value == 40 && range.step == 5 && range.unit == "%");
    Registry &all = screen.registry();
    CHECK(all.operate("go", {.op = Op::Invoke}) == Result::Done && presses == 1);
    CHECK(all.operate("go", {.op = Op::Set}) == Result::Unsupported);
    CHECK(all.operate("gone", {}) == Result::Unknown);
    told = 0;
    CHECK(all.operate("light", {.op = Op::Flip}) == Result::Done && light->on());
    CHECK(all.operate("volume", {.op = Op::Nudge, .delta = 2}) == Result::Done && loud->value() == 50);
    CHECK(all.operate("volume", {.op = Op::Set, .value = 1e9}) == Result::Done && loud->value() == 100);
    CHECK(all.operate("volume", {.op = Op::Nudge, .delta = 1}) == Result::NoEffect);
    CHECK(all.operate("volume", {.op = Op::Set, .value = NAN}) == Result::BadArguments);
    sim::run(20);
    CHECK(told == 1);           // Once for all of them
    CHECK(all.operate("period", {.op = Op::Select, .option = "week"}) == Result::Done && days->chosen() == 1);
    CHECK(all.operate("period", {.op = Op::Select, .option = "year"}) == Result::UnknownOption);
    CHECK(all.operate("period", {.op = Op::Move, .delta = -1}) == Result::Done && days->chosen() == 1);
    CHECK(screen.find("period").focused == 0);
    go->set_enabled(false);
    CHECK(!screen.find("go").enabled && all.operate("go", {}) == Result::NoEffect);
    light->set_hidden(true);
    CHECK(screen.find("light").id.empty() && all.operate("light", {.op = Op::Flip}) == Result::Unknown);
    loud->remove();
    CHECK(screen.find("volume").id.empty());
}

static void lifetimes()
{
    // A button that deletes itself, one that deletes everything, a slider deleted while it is dragged
    {
        Screen screen;
        lv_obj_t *in = screen.column();
        Ref<Button> self;
        self = button(in, {.label = "Me", .on_press = [&] { self->remove(); }});
        tap(*self);
        CHECK(!self);
        self = button(in, {.label = "Me", .on_press = [&] { self->remove(); }});
        screen.stage->press();
        screen.stage->press();
        CHECK(!self);
        self = button(in, {.label = "Me", .on_press = [&] { lv_obj_clean(screen.root); }});
        CHECK(screen.registry().operate("me", {}) == Result::Done);
        CHECK(!self && screen.stage);
        sim::run(100);
    }
    {
        Screen screen;
        lv_obj_t *in = screen.column();
        Ref<Slider> gone;
        gone = slider(in, {.label = "Gone", .on_change = [&](float) { if (gone) gone->remove(); }});
        const lv_point_t at = middle(*gone);
        sim::drag(at.x, at.y + 15, 80, 0);
        CHECK(!gone);
        gone = slider(in, {.label = "Gone"});
        screen.stage->focus(gone.get(), 0, true);
        lv_obj_delete(gone->obj());
        CHECK(!gone && !screen.stage->held());
        screen.stage->turn(1);
        screen.stage->press();
        sim::run(9000);
    }
    {
        Screen screen;
        const Ref<Stage> stage = screen.stage;
        const auto busy = button(screen.column(), {.label = "Busy", .on_press = [] {
            lv_obj_t *old = lv_screen_active();
            lv_screen_load(lv_obj_create(nullptr));
            lv_obj_delete(old);
        }});
        busy->set_loading(true);
        spinner(screen.root);
        busy->set_loading(false);
        stage->press();
        stage->press();
        CHECK(!stage && !busy);
        sim::run(300);
    }
}

static void skins_change_in_place()
{
    Screen screen;
    lv_obj_t *in = screen.column();
    const auto go = button(in, {.label = "Go"});
    const auto loud = slider(in, {.label = "Volume", .value = 40});
    dial(in, {.label = "Heat", .size = 200});
    screen.stage->focus(loud.get(), 0, true);
    for (int i = 0; i < 2 * Skins::COUNT; i++) {
        screen.stage->set_skin(Skins::at(i % Skins::COUNT));
        sim::run(60);
        CHECK(sim::pixels[233 * 466 + 3] == lv_color_to_u16(lv_color_hex(Skins::at(i % Skins::COUNT).colors.background.color)));
    }
    CHECK(go && loud && loud->value() == 40 && screen.stage->held());
}

int main(int, char **arguments)
{
    sim::start(466, 466, arguments[1]);
    const Fonts all(sim::font(20), sim::font(26), sim::font(34), sim::font(64));
    fonts = &all;
    const std::pair<const char *, void (*)()> tests[] = {
        {"skins", skins},
        {"text", text},
        {"touch and dial", touch_and_dial},
        {"one value", one_value_needs_no_press},
        {"ranges", ranges},
        {"semantics", semantics},
        {"lifetimes", lifetimes},
        {"skins in place", skins_change_in_place},
        {"focus mark", focus_mark_survives_partial_drawing},
    };
    for (const auto &[name, test] : tests) {
        part = name;
        test();
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
