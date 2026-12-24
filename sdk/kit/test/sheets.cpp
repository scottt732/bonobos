// Draws every component in every skin: run.sh pictures
#include <functional>
#include <string>
#include <vector>
#include "kit/kit.hpp"
#include "sim.hpp"

using namespace kit;

struct Specimen {
    const char *name;
    int width, height;          // The part of the screen that is shown, around its middle
    std::function<void(lv_obj_t *, Stage &)> build;
};

static void in_the_middle(lv_obj_t *root, const std::function<void(lv_obj_t *)> &fill)
{
    lv_obj_t *column = in_a_column(root);
    lv_obj_set_width(column, 354);
    lv_obj_center(column);
    fill(column);
}

static std::vector<Specimen> specimens()
{
    std::vector<Specimen> all;
    const auto add = [&](const char *name, int height, std::function<void(lv_obj_t *, Stage &)> fill) {
        all.push_back({name, 400, height, [fill](lv_obj_t *root, Stage &stage) { in_the_middle(root, [&](lv_obj_t *in) { fill(in, stage); }); }});
    };
    add("button", 400, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *row = in_a_row(in);
        button(row, {.label = "Save"});
        button(row, {.label = "Cancel", .variant = Variant::Soft, .tone = Tone::Neutral});
        row = in_a_row(in);
        button(row, {.label = "Share", .icon = &icons::share, .variant = Variant::Outline});
        button(row, {.label = "Skip", .variant = Variant::Ghost});
        row = in_a_row(in);
        button(row, {.label = "Delete", .icon = &icons::trash, .variant = Variant::Soft, .tone = Tone::Danger, .size = Size::Small});
        button(row, {.label = "Off", .size = Size::Small})->set_enabled(false);
        button(row, {.label = "Busy", .size = Size::Small})->set_loading(true);
        const Ref<Button> wide = button(in, {.label = "Start the timer", .icon = &icons::play, .width = FILL});
        stage.turn_to(wide.get(), 0);
    });
    add("icon_button", 120, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in);
        icon_button(row, icons::heart, "Like", {}, Variant::Solid);
        icon_button(row, icons::settings, "Settings", {});
        icon_button(row, icons::bell, "Alerts", {}, Variant::Outline);
        icon_button(row, icons::more, "More", {}, Variant::Ghost);
    });
    add("segmented", 200, [](lv_obj_t *in, Stage &) {
        segmented(in, {.label = "Period", .choices = {{"", "Day"}, {"", "Week"}, {"", "Month"}}, .chosen = 1});
        segmented(in, {.label = "Mode", .choices = {{"heat", "", &icons::flame}, {"cool", "", &icons::snow}, {"off", "", &icons::power}}, .chosen = 0});
    });
    add("switch", 200, [](lv_obj_t *in, Stage &stage) {
        toggle(in, {.label = "Wi-Fi", .on = true, .width = FILL});
        toggle(in, {.label = "Bluetooth", .on = false, .width = FILL});
        stage.turn_to(toggle(in, {.label = "Night light", .on = true, .width = FILL}).get(), 0);
    });
    add("checkbox", 200, [](lv_obj_t *in, Stage &) {
        checkbox(in, {.label = "Flour", .on = true, .width = FILL});
        checkbox(in, {.label = "Two eggs", .width = FILL});
        checkbox(in, {.label = "Sold out", .on = true, .width = FILL})->set_enabled(false);
    });
    add("radio", 240, [](lv_obj_t *in, Stage &stage) {
        const Ref<Radio> r = radio(in, {.label = "Size", .choices = {{"", "Small"}, {"", "Medium"}, {"", "Large"}}, .chosen = 1});
        stage.turn_to(r.get(), 2);
    });
    add("chip", 180, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in);
        chip(row, {.label = "Vegan", .on = true});
        chip(row, {.label = "Quick", .icon = &icons::clock});
        chip(row, {.label = "Spicy", .icon = &icons::flame, .on = true});
        chip(row, {.label = "Baking"});
    });
    add("slider", 300, [](lv_obj_t *in, Stage &stage) {
        const auto held = slider(in, {.label = "Volume", .value = 40, .unit = "%"});
        slider(in, {.label = "Balance", .value = -3, .min = -10, .max = 10});
        slider(in, {.id = "light", .value = 70, .icon = &icons::sun});
        stage.focus(held.get(), 0, true);
    });
    add("range_slider", 140, [](lv_obj_t *in, Stage &stage) {
        const auto r = range_slider(in, {.label = "Comfort", .low = 19, .high = 23, .min = 10, .max = 30, .unit = "\xC2\xB0"});
        stage.focus(r.get(), 0, true);
    });
    all.push_back({"dial", 466, 466, [](lv_obj_t *root, Stage &) {
        lv_obj_center(dial(root, {.label = "Living room", .value = 21.5, .min = 5, .max = 30, .step = 0.5, .unit = "\xC2\xB0", .icon = &icons::flame})->obj());
    }});
    add("number", 170, [](lv_obj_t *in, Stage &) {
        number(in, {.label = "Servings", .value = 4, .min = 1, .max = 12, .width = FILL});
        number(in, {.id = "minutes", .value = 0, .max = 90, .unit = "min"});
    });
    add("rating", 90, [](lv_obj_t *in, Stage &) { rating(in, {.value = 3}); });
    add("progress", 200, [](lv_obj_t *in, Stage &) {
        progress(in, {.label = "Downloading", .value = 0.64f});
        progress(in, {.value = 0.9f, .tone = Tone::Success});
        progress(in, {.value = 0.15f, .tone = Tone::Danger});
    });
    add("progress_ring", 170, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 40);
        progress_ring(row, {.value = 0.72f});
        progress_ring(row, {.value = 0.35f, .text = "2:10", .tone = Tone::Warning});
    });
    all.push_back({"gauge", 400, 340, [](lv_obj_t *root, Stage &) {
        lv_obj_center(gauge(root, {.label = "Pressure", .value = 1.9f, .max = 4, .step = 0.1f, .unit = "bar",
                                   .bands = {{1, Tone::Warning}, {2.5f, Tone::Success}, {4, Tone::Danger}}})->obj());
    }});
    add("spinner", 90, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 40);
        spinner(row, Size::Small);
        spinner(row, Size::Medium);
        spinner(row, Size::Large);
    });
    add("skeleton", 200, [](lv_obj_t *in, Stage &) {
        skeleton(in, SkeletonShape::Circle, NATURAL, 72);
        skeleton(in, SkeletonShape::Line);
        skeleton(in, SkeletonShape::Line, 220);
    });
    add("stat", 180, [](lv_obj_t *in, Stage &) {
        stat(in, {.label = "Outside", .value = "18.4", .unit = "\xC2\xB0" "C", .change = "2.1 warmer than yesterday", .icon = &icons::sun});
    });
    add("sparkline", 240, [](lv_obj_t *in, Stage &) {
        sparkline(in, {.values = {3, 4, 3.5f, 5, 6, 5.2f, 7, 6.4f, 8, 7.5f}});
        sparkline(in, {.values = {3, 6, 4, 8, 5, 9, 7}, .bars = true});
    });
    add("badge", 150, [](lv_obj_t *in, Stage &) {
        lv_obj_t *line = in_a_row(in);
        badge(line, {.text = "3"});
        badge(line, {.text = "New", .tone = Tone::Success});
        badge(line, {.text = "99+", .tone = Tone::Danger});
        badge(line, {});
        line = in_a_row(in);
        badge(line, {.text = "Beta", .variant = Variant::Soft});
        badge(line, {.text = "Paused", .tone = Tone::Warning, .variant = Variant::Outline});
    });
    add("avatar", 120, [](lv_obj_t *in, Stage &) {
        lv_obj_t *line = in_a_row(in, 20);
        avatar(line, {.name = "Ada Byron", .size = Size::Large, .dot = true});
        avatar(line, {.name = "Max", .tone = Tone::Success});
        avatar(line, {.icon = &icons::person, .tone = Tone::Neutral});
    });
    add("card", 340, [](lv_obj_t *in, Stage &) {
        card(in, {.title = "Kitchen", .text = "Two lights are on, and the window is open.", .icon = &icons::bulb});
        lv_obj_t *inside = card(in, {.title = "Heating"})->content();
        slider(inside, {.id = "heat", .value = 60, .icon = &icons::flame});
    });
    add("row", 420, [](lv_obj_t *in, Stage &stage) {
        section(in, "Home", "4 devices");
        lv_obj_t *rows = card(in, {.gap = 0, .flush = true})->content();
        row(rows, {.label = "Wi-Fi", .value = "Attic", .icon = &icons::wifi, .trailing = Trailing::Chevron, .on_press = [] {}});
        const auto lit = row(rows, {.label = "Porch", .detail = "On until sunrise", .icon = &icons::bulb, .tone = Tone::Primary, .trailing = Trailing::Switch, .on = true});
        row(rows, {.label = "Ada Byron", .avatar = "Ada Byron", .trailing = Trailing::Check, .on = true});
        row(rows, {.label = "Forget", .icon = &icons::trash, .tone = Tone::Danger, .on_press = [] {}});
        stage.turn_to(lit.get(), 0);
    });
    add("divider", 110, [](lv_obj_t *in, Stage &) {
        divider(in);
        divider(in, "or");
    });
    add("text", 220, [](lv_obj_t *in, Stage &) {
        text(in, {.text = "Good morning", .title = true});
        text(in, {.text = "It will rain from four until about seven, so take a coat.", .muted = true});
    });
    add("alert", 360, [](lv_obj_t *in, Stage &) {
        alert(in, {.title = "Update ready", .text = "It takes two minutes.", .can_close = true});
        alert(in, {.title = "Saved", .tone = Tone::Success});
        alert(in, {.title = "Battery low", .text = "The front door lock has a week left.", .tone = Tone::Warning});
    });
    add("empty", 270, [](lv_obj_t *in, Stage &) { empty(in, {.icon = &icons::bell, .title = "All quiet", .text = "Messages from your home will be here."}); });
    add("timeline", 270, [](lv_obj_t *in, Stage &) {
        timeline(in, {{.title = "Picked up", .detail = "In Berlin", .time = "9:12"},
                      {.title = "On the way", .detail = "Three stops before you", .time = "13:40"},
                      {.title = "Delivered", .done = false}});
    });
    add("steps", 120, [](lv_obj_t *in, Stage &) { steps(in, {"Cart", "Address", "Pay", "Done"}, 2); });
    add("breadcrumb", 90, [](lv_obj_t *in, Stage &) {
        breadcrumb(in, "Folder", {{"home", "Home", &icons::home}, {"", "Music"}, {"", "Albums"}, {"", "Live"}});
    });
    add("table", 260, [](lv_obj_t *in, Stage &) {
        table(in, {.head = {"City", "High", "Low"}, .rows = {{"Oslo", "4", "-2"}, {"Lisbon", "17", "11"}, {"San Francisco", "15", "9"}, {"Tokyo", "12", "5"}},
                   .align = {Align::Left, Align::Right, Align::Right}});
    });
    add("tabs", 200, [](lv_obj_t *in, Stage &) {
        tabs(in, {.label = "View", .choices = {{"", "Lights"}, {"", "Heat"}, {"", "Music"}}, .chosen = 1});
        tabs(in, {.label = "Day", .choices = {{"", "Monday"}, {"", "Tuesday"}, {"", "Wednesday"}, {"", "Thursday"}}, .chosen = 1});
    });
    add("dots", 60, [](lv_obj_t *in, Stage &) { dots(in, 5, 2); });
    add("carousel", 260, [](lv_obj_t *in, Stage &) {
        const auto pages = carousel(in, {.label = "Rooms"});
        for (const char *room : {"Kitchen", "Attic", "Garden"}) {
            stat(pages->add_page(room), {.label = room, .value = "21", .unit = "\xC2\xB0" "C"});
        }
    });
    const auto screen = [&](const char *name, std::function<void(lv_obj_t *, Stage &)> fill) { all.push_back({name, 466, 466, std::move(fill)}); };
    screen("list", [](lv_obj_t *root, Stage &stage) {
        const auto places = list(root, "Go to", {{.label = "Living room", .icon = &icons::home, .chosen = true}, {.label = "Kitchen", .icon = &icons::flame},
                                                 {.label = "Bathroom", .icon = &icons::drop}, {.label = "Garden", .icon = &icons::sun},
                                                 {.label = "Forget all", .icon = &icons::trash, .tone = Tone::Danger}}, {});
        places->show(2);
        stage.aim();
    });
    add("wheel", 230, [](lv_obj_t *in, Stage &) {
        wheel(in, {.label = "Brew", .items = {"Filter", "Espresso", "Lungo", "Ristretto"}, .chosen = 1});
    });
    add("select", 200, [](lv_obj_t *in, Stage &) {
        select(in, {.label = "Output", .choices = {{"", "Kitchen speaker", &icons::speaker}, {"", "Headphones"}}});
        select(in, {.choices = {{"", "One"}}, .chosen = -1});
    });
    add("menu", 100, [](lv_obj_t *in, Stage &) {
        lv_obj_t *line = in_a_row(in);
        menu(line, {.label = "Share", .icon = &icons::share, .items = {{.label = "Copy"}}});
        menu(line, {.icon = &icons::more, .items = {{.label = "Copy"}}});
    });
    screen("radial", [](lv_obj_t *root, Stage &stage) {
        const auto ring = radial(root, {.label = "Mode", .items = {{.label = "Heat", .icon = &icons::flame}, {.label = "Cool", .icon = &icons::snow}, {.label = "Dry", .icon = &icons::drop},
                                                                   {.label = "Fan", .icon = &icons::refresh}, {.label = "Sleep", .icon = &icons::moon}, {.label = "Off", .icon = &icons::power}}});
        lv_obj_center(ring->obj());
        stage.turn_to(ring.get(), 1);
    });
    add("accordion", 300, [](lv_obj_t *in, Stage &) {
        accordion(in, {.label = "Filter", .icon = &icons::drop, .text = "Rinse it every week, and change it when the light turns red.", .open = true});
        accordion(in, {.label = "Water", .icon = &icons::info});
        accordion(in, {.label = "Beans"});
    });
    screen("dialog", [](lv_obj_t *root, Stage &stage) {
        stat(root, {.label = "Behind", .value = "42"});
        dialog(stage, {.title = "Delete this recipe?", .text = "It is gone from all your devices.", .icon = &icons::trash, .tone = Tone::Danger,
                       .buttons = {{.label = "Keep"}, {.label = "Delete", .tone = Tone::Danger}}});
        stage.turn(0);
    });
    screen("sheet", [](lv_obj_t *root, Stage &stage) {
        lv_obj_t *in = in_a_column(root);
        button(in, {.label = "Behind"});
        const auto open = sheet(stage, {.title = "Lamp"});
        slider(open->content(), {.label = "Brightness", .value = 60, .unit = "%"});
        toggle(open->content(), {.label = "Follow the sun", .on = true, .width = FILL});
        segmented(open->content(), {.label = "Colour", .choices = {{"", "Warm"}, {"", "Cool"}}, .width = FILL});
    });
    screen("popover", [](lv_obj_t *root, Stage &) {
        const auto one = button(root, {.label = "Volume", .icon = &icons::speaker});
        lv_obj_align(one->obj(), LV_ALIGN_CENTER, 0, 70);
        lv_obj_t *in = popover(*one)->content();
        slider(in, {.label = "Kitchen", .value = 30});
        toggle(in, {.label = "Mute", .width = FILL});
    });
    screen("toast", [](lv_obj_t *root, Stage &stage) {
        lv_obj_center(button(root, {.label = "Archive"})->obj());
        toast(stage, {.text = "Moved to the archive", .icon = &icons::check, .action = "Undo", .ms = 100000});
    });
    add("hint", 200, [](lv_obj_t *in, Stage &) { hint(*icon_button(in, icons::heart, "Like", {}), "Like this song", 100000); });
    screen("keypad", [](lv_obj_t *root, Stage &) {
        const auto keys = keypad(root, {.label = "Enter the code"});
        lv_obj_align(keys->obj(), LV_ALIGN_CENTER, 0, 0);
        keys->activate(4);
        keys->activate(1);
    });
    add("time_picker", 230, [](lv_obj_t *in, Stage &stage) {
        const auto wake = time_picker(in, {.label = "Wake up", .hour = 6, .minute = 45, .step = 5});
        stage.focus(wake.get(), 0, true);
    });
    screen("color_picker", [](lv_obj_t *root, Stage &) { lv_obj_center(color_picker(root, {.label = "Lamp", .hue = 200, .light = 55})->obj()); });
    screen("calendar", [](lv_obj_t *root, Stage &) {
        const auto days = calendar(root, {.date = {2026, 12, 22}, .marked = [](const Date &day) { return day.day % 9 == 4; }});
        lv_obj_align(days->obj(), LV_ALIGN_CENTER, 0, 10);
    });
    add("transport", 130, [](lv_obj_t *in, Stage &) { transport(in, {.playing = true, .on_previous = [] {}, .on_next = [] {}}); });
    screen("now_playing", [](lv_obj_t *root, Stage &) {
        now_playing(root, {.title = "Night Drive", .artist = "The Lanterns", .seconds = 230, .at = 84, .on_seek = [](float) {},
                           .transport = {.playing = true, .on_previous = [] {}, .on_next = [] {}}});
    });
    return all;
}

// What a very small screen makes of it, in black and white
static std::vector<std::function<void(lv_obj_t *, Stage &)>> tiny_screens()
{
    return {
        [](lv_obj_t *root, Stage &stage) {
            lv_obj_t *in = page(root)->content();
            toggle(in, {.label = "Fan", .on = true, .width = FILL});
            slider(in, {.label = "Level", .value = 40, .unit = "%"});
            stage.turn_to(button(in, {.label = "Timer", .width = FILL}).get(), 0);
        },
        [](lv_obj_t *root, Stage &) {
            list(root, "Songs", {{.label = "Aurora"}, {.label = "Borealis"}, {.label = "Comet"}, {.label = "Dusk"}}, {})->show(1);
        },
        [](lv_obj_t *root, Stage &stage) { dialog(stage, {.title = "Delete it?", .buttons = {{.label = "No"}, {.label = "Yes"}}}); (void)root; },
        [](lv_obj_t *root, Stage &) { lv_obj_center(keypad(root, {.label = "Code"})->obj()); },
        [](lv_obj_t *root, Stage &stage) {
            const auto time = time_picker(root, {.hour = 6, .minute = 45});
            lv_obj_center(time->obj());
            stage.focus(time.get(), 0, true);
        },
        [](lv_obj_t *root, Stage &) {
            now_playing(root, {.title = "Night Drive", .artist = "Lanterns", .seconds = 230, .at = 84, .transport = {.playing = true, .on_previous = [] {}, .on_next = [] {}}});
        },
    };
}

int main(int count, char **arguments)
{
    const std::string out = arguments[2], only = count > 3 ? arguments[3] : "";
    sim::start(466, 466, arguments[1]);
    const Fonts fonts(sim::font(20), sim::font(26), sim::font(34), sim::font(64));
    for (const Specimen &specimen : specimens()) {
        if (!only.empty() && only != specimen.name) {
            continue;
        }
        for (int i = 0; i < Skins::COUNT; i++) {
            lv_obj_t *screen = lv_obj_create(nullptr);
            lv_screen_load(screen);
            const Ref<Stage> stage = Stage::create(screen, {Skins::at(i), Metrics::of(466, 466, true), fonts, {}});
            specimen.build(screen, *stage);
            sim::run(700);
            const int x = (466 - specimen.width) / 2, y = (466 - specimen.height) / 2;
            sim::save(out + "/" + specimen.name + "." + std::to_string(i) + ".ppm",
                      {x, y, x + specimen.width - 1, y + specimen.height - 1}, specimen.height == 466, Skins::at(i).one_bit());
            lv_obj_t *empty = lv_obj_create(nullptr);
            lv_screen_load(empty);
            lv_obj_delete(screen);
        }
    }
    if (!only.empty() && only != "tiny") {
        return 0;
    }
    sim::start(128, 64, nullptr);
    const Fonts small(&lv_font_unscii_8, &lv_font_unscii_8, &lv_font_unscii_8, &lv_font_unscii_8);
    int number = 0;
    for (const auto &build : tiny_screens()) {
        lv_obj_t *old = lv_screen_active();
        lv_obj_t *screen = lv_obj_create(nullptr);
        lv_screen_load(screen);
        lv_obj_delete(old);
        build(screen, *Stage::create(screen, {ink(), Metrics::of(128, 64, false), small, {}}));
        sim::run(300);
        sim::save(out + "/tiny." + std::to_string(number++) + ".ppm", {0, 0, 127, 63}, false, true);
    }
    return 0;
}
