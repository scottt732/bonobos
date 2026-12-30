#pragma once

#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include "arxenal/arxenal.hpp"

// Every component, as an example shows it. sheets.cpp draws the pictures of the README from this, and the desktop program
// its pages.
using namespace arx;

struct Specimen {
    const char *name, *group;
    int width, height;          // The part of the screen that a picture shows, around its middle
    bool in_column;             // One of several below each other. Otherwise it is made for the screen itself
    bool alone;                 // It would be over what is beside it
    std::function<void(lv_obj_t *, Stage &)> fill;

    void show(lv_obj_t *root, Stage &stage) const       // On a screen of its own
    {
        if (!in_column) {
            fill(root, stage);
            return;
        }
        lv_obj_t *column = in_a_column(root);
        lv_obj_set_width(column, 354);
        lv_obj_center(column);
        fill(column, stage);
    }
};

inline std::vector<Specimen> specimens()
{
    std::vector<Specimen> all;
    const char *group = "Buttons and switches";
    using Fill = std::function<void(lv_obj_t *, Stage &)>;
    const auto add = [&](const char *name, int height, Fill fill, bool alone = false) { all.push_back({name, group, 400, height, true, alone, std::move(fill)}); };
    const auto screen = [&](const char *name, Fill fill, int width = 466, int height = 466) { all.push_back({name, group, width, height, false, true, std::move(fill)}); };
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
    add("form", 330, [](lv_obj_t *in, Stage &stage) {
        toggle(in, {.label = "Pump", .on = true, .changed = true, .now = "off"});
        slider(in, {.label = "Level", .value = 60, .unit = "%", .changed = true, .now = "55%"});
        const auto one = checkbox(in, {.label = "Follow the sun", .on = true, .width = NATURAL, .changed = true});
        stage.turn_to(one.get(), 0);
    });
    group = "Values";
    add("slider", 300, [](lv_obj_t *in, Stage &stage) {
        const auto held = slider(in, {.label = "Volume", .value = 40, .unit = "%"});
        slider(in, {.label = "Balance", .value = -3, .min = -10, .max = 10});
        slider(in, {.id = "light", .value = 70, .icon = &icons::sun});
        stage.focus(held.get(), 0, true);
    });
    add("fader", 400, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *row = in_a_row(in, 8);
        const auto held = fader(row, {.label = "Volume", .value = -12, .min = -60, .max = 6, .unit = "dB", .ruler = true, .marks = {{0, "0 dB"}}, .scale = {{0, -60}, {0.2, -30}, {0.55, -10}, {0.8, 0}, {1, 6}}});
        fader(row, {.label = "Pan", .value = 0, .min = -50, .max = 50, .tone = Tone::Success, .fill = FillFrom::None, .marks = {{0, "Mid"}}});
        stage.focus(held.get(), 0, true);
    });
    add("marks", 350, [](lv_obj_t *in, Stage &stage) {
        const auto held = slider(in, {.label = "Cutoff", .value = 440, .min = 20, .max = 20000, .unit = "Hz", .marks = {{100, "100"}, {1000, "1k"}, {10000, "10k"}}, .scale = ScaleKind::Log});
        slider(in, {.label = "Gain", .value = -6, .min = -60, .max = 6, .unit = "dB", .fill_from = 0, .marks = {{0}}});
        number(in, {.value = 0, .min = -12, .max = 12, .marks = {{-12, "Octave"}, {0, "In tune"}, {12, "Octave"}}});
        stage.focus(held.get(), 0, true);
    });
    add("dial_endless", 200, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 20);
        const auto shape = dial(row, {.label = "Shape", .value = 2, .max = 4, .size = 160, .endless = true, .fill = FillFrom::None, .marks = {{0}, {1}, {2}, {3}, {4}}, .says = {{0, "Sine"}, {1, "Triangle"}, {2, "Saw"}, {3, "Square"}, {4, "Noise"}}});
        shape->turned(1), shape->set_value(2);
        dial(row, {.label = "Drive", .value = 35, .step = 5, .size = 160, .endless = true})->turned(2);
    });
    screen("dial_marks", [](lv_obj_t *root, Stage &) {
        lv_obj_center(dial(root, {.label = "Pan", .value = 0, .min = -50, .max = 50, .marks = {{-50, "Left"}, {0, "Middle"}, {50, "Right"}}, .says = [](float value) { return value == 0 ? std::string("C") : std::to_string(static_cast<int>(fabsf(value))) + (value < 0 ? " L" : " R"); }})->obj());
    });
    add("cell", 130, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 6);
        cell(row, {.label = "Kick", .on = true, .amount = 1});
        cell(row, {.label = "Snare", .on = true, .amount = 0.3f, .color = 0xFF6F73});
        cell(row, {.label = "Hat", .amount = 0.6f});
        cell(row, {.label = "Clap", .held = true});
    });
    add("cell_grid", 320, [](lv_obj_t *in, Stage &stage) {
        const auto grid = cell_grid(in, {.label = "Matrix", .rows = {{"", "LFO"}, {"", "Env"}, {"", "Wheel"}}, .columns = {{"", "Pitch"}, {"", "Cut"}, {"", "Pan"}, {"", "Vol"}},
                                         .cells = {{"lfo", "pitch", true, 0.15f}, {"lfo", "pan", true, -0.8f}, {"env", "cut", true, 0.75f}, {"env", "vol", true, 1}, {"wheel", "cut", false, -0.5f}, {"wheel", "vol", true, 0, 0xFFC93C}, {"wheel", "pitch", true, 0.5f, {}, true}}, .two_sided = true});
        stage.turn_to(grid.get(), 5);
    });
    add("range_slider", 140, [](lv_obj_t *in, Stage &stage) {
        const auto r = range_slider(in, {.label = "Comfort", .low = 19, .high = 23, .min = 10, .max = 30, .unit = "\xC2\xB0"});
        stage.focus(r.get(), 0, true);
    });
    screen("dial", [](lv_obj_t *root, Stage &) {
        lv_obj_center(dial(root, {.label = "Living room", .value = 21.5, .min = 5, .max = 30, .step = 0.5, .unit = "\xC2\xB0", .icon = &icons::flame})->obj());
    });
    add("number", 240, [](lv_obj_t *in, Stage &) {
        number(in, {.label = "Servings", .value = 4, .min = 1, .max = 12, .width = FILL});
        number(in, {.id = "minutes", .value = 0, .max = 90, .unit = "min"});
        number(in, {.label = "Cups", .value = {}, .width = FILL});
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
    screen("gauge", [](lv_obj_t *root, Stage &) {
        lv_obj_center(gauge(root, {.label = "Pressure", .value = 1.9f, .max = 4, .step = 0.1f, .unit = "bar",
                                   .bands = {{1, Tone::Warning}, {2.5f, Tone::Success}, {4, Tone::Danger}}})->obj());
    }, 400, 340);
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
        stat(in, {.label = "Outside", .value = "18.4", .unit = "\xC2\xB0" "C", .change = "2.1 since yesterday", .trend = Trend::Up, .icon = &icons::sun});
    });
    add("sparkline", 240, [](lv_obj_t *in, Stage &) {
        sparkline(in, {.values = {3, 4, 3.5f, 5, 6, 5.2f, 7, 6.4f, 8, 7.5f}});
        sparkline(in, {.values = {3, 6, 4, 8, 5, 9, 7}, .marked = 5, .bars = true});
    });
    add("reading", 330, [](lv_obj_t *in, Stage &) {
        reading(in, {.label = "Room", .value = 21.5f, .step = 0.5f, .unit = "\xC2\xB0" "C", .past = {19, 19, 19.5f, 20, NAN, NAN, 20.5f, 20.5f, 21, 21, 21.5f}});
        reading(in, {.label = "Hall", .value = 21.1f, .step = 0.1f, .unit = "\xC2\xB0" "C", .past = {21, 21.1f, 21, 21, 21.1f, 21, 21.1f}, .least_step = 0.1f});
        reading(in, {.label = "Cellar", .unit = "%", .past = {60, 62, NAN, 61, NAN}});
        reading(in, {.label = "Water in the tank by the pier", .value = 482, .unit = "l", .past = {700, 690, 640, 600, 590, 530, 482}, .tone = Tone::Success});
    });
    group = "Showing things";
    add("marquee", 210, [](lv_obj_t *in, Stage &) {
        marquee(in, {.text = "Night Drive, live from the harbour on the last evening of the year", .title = true, .clock = [] { return static_cast<int64_t>(lv_tick_get()); }});
        marquee(in, {.text = "The Lanterns", .muted = true, .align = Align::Center});
        marquee(in, {.text = "These words are too long for their place, and stand still", .moves = false});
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
    add("row", 300, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *rows = card(in, {.gap = 0, .flush = true})->content();
        row(rows, {.label = "Wi-Fi", .value = "Attic", .icon = &icons::wifi, .trailing = Trailing::Chevron, .on_press = [] {}});
        const auto lit = row(rows, {.label = "Porch", .detail = "On until sunrise", .icon = &icons::bulb, .tone = Tone::Primary, .trailing = Trailing::Switch, .on = true});
        row(rows, {.label = "Ada Byron", .avatar = "Ada Byron", .trailing = Trailing::Check, .on = true});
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
    group = "Choosing and moving";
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
    add("pager", 90, [](lv_obj_t *in, Stage &) { pager(in, {.page = 1, .count = 9}); });
    add("bottom_bar", 110, [](lv_obj_t *in, Stage &) { bottom_bar(in, {.choices = {{"", "Home", &icons::home}, {"", "Light", &icons::bulb}, {"", "Heat", &icons::flame}, {"", "More", &icons::menu}}, .chosen = 1}); });
    group = "Over other things";
    screen("drawer", [](lv_obj_t *root, Stage &stage) {
        stat(root, {.label = "Behind", .value = "42"});
        drawer(stage, {.title = "House", .choices = {{"", "Kitchen", &icons::flame}, {"", "Living room", &icons::home}, {"", "Garden", &icons::sun}, {"", "Cellar", &icons::lock}, {"", "Attic", &icons::star}}, .chosen = 1});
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
    add("hint", 200, [](lv_obj_t *in, Stage &) { hint(*icon_button(in, icons::heart, "Like", {}), "Like this song", 100000); }, true);
    group = "Codes, times, colours, days";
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
    group = "Charts";
    add("line_chart", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = line_chart(in, {.label = "Outside", .points = {{"Mon", 3}, {"Tue", 7.5f}, {"Wed", 12}, {"Thu", 9}, {"Fri", 11.5f}, {"Sat", 14}, {"Sun", 13}}, .step = 0.5f, .unit = "\xC2\xB0", .filled = true});
        stage.focus(one.get(), 0, true);
        stage.turn(-3);
    });
    add("chart_with_holes", 420, [](lv_obj_t *in, Stage &) {
        line_chart(in, {.label = "Cellar", .points = {{"8:00", 11}, {"", 12}, {"", 12.5f}, {"", NAN}, {"", NAN}, {"", 14}, {"", NAN}, {"", 13}, {"", 12.5f}, {"10:15", 13.5f}}, .step = 0.5f, .unit = "\xC2\xB0", .filled = true});
        sparkline(in, {.values = {3, 4, 3.5f, NAN, 6, NAN, 7, 6.4f, 8, 7.5f}});
    });
    add("several_lines", 360, [](lv_obj_t *in, Stage &stage) {
        const auto one = line_chart(in, {.label = "Heat", .points = {{"Mon"}, {"Tue"}, {"Wed"}, {"Thu"}, {"Fri"}, {"Sat"}, {"Sun"}}, .series = {{.label = "Inside", .values = {20, 21, 21, 20, 22, 21, 21}}, {.label = "Outside", .values = {3, 7, 12, 9, NAN, 14, 13}}}, .unit = "\xC2\xB0"});
        stage.focus(one.get(), 0, true);
        stage.turn(-3);
    });
    add("bar_chart", 300, [](lv_obj_t *in, Stage &) {
        bar_chart(in, {.label = "Balance", .points = {{"Jan", 40}, {"Feb", -15}, {"Mar", -30}, {"Apr", 22}, {"May", 35}}, .point = 2, .tone = Tone::Success, .height = 180});
    });
    add("level_meter", 290, [](lv_obj_t *in, Stage &) {
        level_meter(in, {.label = "Left", .value = 62, .peak = 84, .unit = "%", .bands = {{70, Tone::Success}, {90, Tone::Warning}, {100, Tone::Danger}}});
        level_meter(in, {.label = "Right", .value = 93, .unit = "%", .bands = {{70, Tone::Success}, {90, Tone::Warning}, {100, Tone::Danger}}});
        level_meter(in, {.label = "Load", .value = 1.4f, .peak = 2.6f, .max = 4, .step = 0.1f});
    });
    add("range_bar", 330, [](lv_obj_t *in, Stage &) {
        range_bar(in, {.label = "Humidity", .value = 48, .low = 40, .high = 60, .unit = "%"});
        range_bar(in, {.label = "Pressure", .value = 1034, .low = 1000, .high = 1020, .min = 950, .max = 1050, .unit = "hPa"});
        range_bar(in, {.label = "pH", .value = 5.4f, .low = 6.5f, .high = 7.5f, .min = 0, .max = 14, .step = 0.1f, .outside = Tone::Danger});
    });
    add("donut", 420, [](lv_obj_t *in, Stage &) { donut(in, {.label = "This week", .shares = {{"Sun", 42}, {"Wind", 27}, {"Bought", 11}}, .unit = "kWh"}); });
    add("usage_bar", 280, [](lv_obj_t *in, Stage &) { usage_bar(in, {.label = "Disk", .shares = {{"Photos", 118}, {"Music", 64}, {"Apps", 41}, {"System", 22}}, .total = 512, .unit = "GB"}); });
    group = "More to show";
    add("status_dot", 170, [](lv_obj_t *in, Stage &) {
        status_dot(in, {.text = "Connected"});
        status_dot(in, {.text = "Low on ink", .tone = Tone::Warning});
        status_dot(in, {.text = "Asleep", .tone = Tone::Neutral, .hollow = true});
    });
    add("qr_code", 340, [](lv_obj_t *in, Stage &) { qr_code(in, {.label = "Pair a phone", .text = "https://arx.invalid/pair?code=1234"}); });
    add("log_view", 300, [](lv_obj_t *in, Stage &stage) {
        const auto one = log_view(in, {.label = "Engine", .lines = {"10:02 Starting", "10:02 Oil 2.1 bar", "10:03 Running", "10:07 Oil 2.4 bar", "10:11 Water 61\xC2\xB0", "10:15 Water 74\xC2\xB0", "10:20 Water 80\xC2\xB0", "10:31 Fan on"}});
        stage.focus(one.get(), 0, true);
        stage.turn(-1);
        one->add("10:40 Fan off"), one->add("10:52 Fan on");
    });
    add("key_values", 340, [](lv_obj_t *in, Stage &) {
        key_values(in, {.title = "This boat", .rows = {{"Name", "Aurora"}, {"Built", "1987"}, {"Harbour", "Behind the old mill, second jetty on the left"}, {"Length", "9.4 m"}, {"Engine", "Diesel, 28 hp"}}});
    });
    add("code_block", 370, [](lv_obj_t *in, Stage &stage) {
        code_block(in, {.label = "Recovery key", .text = "8f14 e45f ceea\n167a 5a36 dedd"});
        const auto one = code_block(in, {.text = "on boot:\n  light(1)\n  wait(500)\n  if button(2) is down then start_the_pump()\n  light(0)\n", .rows = 5, .numbers = true});
        stage.focus(one.get(), 0, true);
    });
    add("badge_row", 220, [](lv_obj_t *in, Stage &) {
        badge_row(in, {.badges = {{.text = "New", .tone = Tone::Success}, {.text = "Beta", .variant = Variant::Soft}, {.text = "Paused", .tone = Tone::Warning, .variant = Variant::Outline}, {.text = "Needs a restart", .tone = Tone::Danger, .variant = Variant::Soft}, {.text = "42", .tone = Tone::Neutral}}});
        badge_row(in, {.badges = {{.text = "Jazz"}, {.text = "Blues"}, {.text = "Folk"}, {.text = "Soul"}, {.text = "Dub"}}, .most = 3, .align = Align::Center});
    });
    add("step_progress", 260, [](lv_obj_t *in, Stage &) {
        step_progress(in, {.steps = {"Account", "Address", "Pay", "Done"}, .step = 1, .value = 0.4f});
        step_progress(in, {.steps = {"Copy", "Check"}, .step = 0, .value = 0.8f, .tone = Tone::Warning});
        step_progress(in, {.steps = {"Copy", "Check", "Restart"}, .step = 3});
    });
    group = "More to choose with";
    add("tree", 310, [](lv_obj_t *in, Stage &stage) {
        const auto one = tree(in, {.label = "Folders", .nodes = {{"", "Music", "", &icons::music, "128"}, {"", "Jazz", "music"}, {"", "Dub", "music"}, {"", "Films", "", &icons::star, "12"}}, .open = {"music"}, .chosen = "dub"});
        stage.turn_to(one.get(), 1);
    });
    screen("transfer_list", [](lv_obj_t *root, Stage &stage) {
        lv_obj_t *in = in_a_column(root);
        lv_obj_set_width(in, 330);
        lv_obj_center(in);
        const auto one = transfer_list(in, {.label = "Playlist", .items = {{"", "Aurora"}, {"", "Borealis"}, {"", "Comet"}, {"", "Dusk"}}, .chosen = {"comet"}, .most = 3});
        stage.turn_to(one.get(), 1);
    });
    add("tag_field", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = tag_field(in, {.label = "Genres", .tags = {"Jazz", "Late night", "Dub", "Folk"}, .most = 6});
        tag_field(in, {.label = "People", .required = true});
        stage.turn_to(one.get(), 1);
    });
    add("combo_box", 200, [](lv_obj_t *in, Stage &) {
        combo_box(in, {.label = "Country", .choices = {{"", "Austria"}, {"", "Belgium"}}, .chosen = 1});
        combo_box(in, {.choices = {{"", "Austria"}}, .hint = "Any town"});
    });
    screen("combo_box_open", [](lv_obj_t *root, Stage &) {
        const auto one = combo_box(root, {.label = "Country", .choices = {{"", "Austria"}, {"", "Belgium"}, {"", "Chile"}, {"", "Denmark"}, {"", "Estonia"}}, .chosen = 1});
        one->open();
    });
    add("stepper", 340, [](lv_obj_t *in, Stage &stage) {
        const Unit celsius = {.label = "\xC2\xB0" "C", .id = "c"}, fahrenheit = {.label = "\xC2\xB0" "F", .id = "f", .factor = 0.5555556f, .offset = -17.77778f, .step = 1};
        stepper(in, {.label = "Heat", .value = 20, .min = 5, .max = 30, .step = 0.5f, .units = {celsius, fahrenheit}});
        const auto one = stepper(in, {.label = "Oven", .value = 200, .min = 50, .max = 250, .step = 5, .units = {celsius, fahrenheit}, .unit = "f"});
        stepper(in, {.value = 9, .min = 1, .max = 9});
        stage.focus(one.get(), 0, true);
        stage.press();
    });
    add("reorder_list", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = reorder_list(in, {.label = "Sources", .items = {{"", "Radio", &icons::music}, {"", "Phone", &icons::speaker}, {"", "Turntable", &icons::star}, {"", "Television", &icons::grid}}});
        stage.focus(one.get(), 1, true);
    });
    add("pad", 340, [](lv_obj_t *in, Stage &stage) {
        const auto one = pad(in, {.label = "Camera", .x = 35, .y = 20, .unit = "\xC2\xB0"});
        stage.focus(one.get(), 0, true);
    });
    screen("pin_pad", [](lv_obj_t *root, Stage &) {
        const auto one = pin_pad(root, {.label = "Front door", .tries = 3});
        lv_obj_center(one->obj());
        one->wrong();
    });
    group = "Dates and lengths of time";
    add("date_field", 290, [](lv_obj_t *in, Stage &stage) {
        const auto held = date_field(in, {.label = "Departure", .value = "2026-12-28", .week = true});
        date_field(in, {.label = "Return", .value = "2025-01-03", .order = DateOrder::YearMonthDay, .first = "2026-01-01"});
        stage.focus(held.get(), 1, true);
    });
    add("date_range", 330, [](lv_obj_t *in, Stage &stage) {
        const auto held = date_range(in, {.label = "Away", .value = "2026-12-24/2027-01-02"});
        date_range(in, {.label = "Back", .value = "2027-01-02/2026-12-24"});
        stage.focus(held.get(), 3, true);
    });
    add("duration_field", 290, [](lv_obj_t *in, Stage &stage) {
        const auto held = duration_field(in, {.label = "Nap", .value = 5400, .seconds = false});
        duration_field(in, {.label = "Trip", .value = 200000, .days = true, .max = 86400});
        stage.focus(held.get(), 1, true);
    });
    add("countdown", 260, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 20);
        countdown(row, {.label = "Tea", .length = 240000, .elapsed = 80000});
        countdown(row, {.length = 60000, .elapsed = 21000, .running = false, .size = 110});
    });
    add("stopwatch", 260, [](lv_obj_t *in, Stage &) {
        stopwatch(in, {.label = "Lap", .elapsed = 83450, .tenths = true});
        stopwatch(in, {.label = "Trip", .elapsed = 3800000, .running = false});
    });
    add("clock", 370, [](lv_obj_t *in, Stage &) {
        clock(in, {.label = "Home", .time = "10:09:36", .size = 170});
        clock(in, {.label = "New York", .time = "4:09", .digits = true, .twelve = true});
    });
    add("weekdays", 220, [](lv_obj_t *in, Stage &stage) {
        const auto one = weekdays(in, {.label = "Alarm", .days = {"monday", "tuesday", "wednesday", "friday"}});
        weekdays(in, {.days = {"sunday"}, .first_weekday = 0});
        stage.turn_to(one.get(), 3);
    });
    add("date_picker", 290, [](lv_obj_t *in, Stage &stage) {
        const auto one = date_picker(in, {.label = "Departure", .value = "2026-12-28"});
        stage.turn(2);
        (void)one;
    });
    group = "Motion and orientation";
    add("level", 440, [](lv_obj_t *in, Stage &) {
        level(in, {.label = "Table", .x = 2.3f, .y = -1.4f, .two_axes = true, .size = 140, .width = 330});
        level(in, {.x = 0.2f, .width = 220});
    });
    add("attitude", 340, [](lv_obj_t *in, Stage &) { attitude(in, {.label = "Boat", .pitch = 8, .roll = 14}); });
    add("compass", 400, [](lv_obj_t *in, Stage &) { compass(in, {.label = "Course", .heading = 271, .target = 300}); });
    screen("compass_fixed", [](lv_obj_t *root, Stage &) {
        lv_obj_t *row = in_a_row(root, 20);
        lv_obj_center(row);
        compass(row, {.label = "North up", .heading = 38, .fixed = true, .size = 180, .width = NATURAL});
        compass(row, {.label = "Gone", .size = 180, .width = NATURAL});
    }, 420, 300);
    add("axes", 330, [](lv_obj_t *in, Stage &) { axes(in, {.label = "Movement", .x = -3.2f, .y = 1.1f, .z = 9.4f, .age = 2, .on_zero = [] {}}); });
    group = "Air and weather";
    add("thermometer", 330, [](lv_obj_t *in, Stage &) {
        thermometer(in, {.label = "Freezer", .value = -11, .zones = {{-40, -15, "good", Tone::Success}, {-15, 20, "Too warm", Tone::Danger}}, .age = 90});
        thermometer(in, {.label = "Attic"});
    });
    add("hygrometer", 240, [](lv_obj_t *in, Stage &) {
        hygrometer(in, {.label = "Bathroom", .value = 72, .temperature = 21});
        hygrometer(in, {.label = "Study", .value = 44});
    });
    add("barometer", 390, [](lv_obj_t *in, Stage &) { barometer(in, {.label = "Pressure", .value = 1018, .samples = {{0, 1015.8f}, {5400, 1016.9f}, {10800, 1018}}}); });
    add("altimeter", 300, [](lv_obj_t *in, Stage &stage) {
        const auto one = altimeter(in, {.label = "Height", .pressure = 954.6f, .reference = 1021, .on_reference = [](float) {}});
        stage.turn(1);
        stage.press();
        (void)one;
    });
    add("air_quality", 330, [](lv_obj_t *in, Stage &) {
        air_quality(in, {.value = 1240});
        air_quality(in, {.kind = AirKind::Particles, .label = "Fine dust", .value = 88});
    });
    add("light_level", 270, [](lv_obj_t *in, Stage &) {
        light_level(in, {.label = "Desk", .value = 420});
        light_level(in, {.kind = LightKind::Uv, .value = 7});
    });
    add("wind", 390, [](lv_obj_t *in, Stage &) { wind(in, {.label = "Pier", .speed = 9.2f, .from = 240, .gust = 14.1f, .size = 200}); });
    group = "Power and place";
    add("battery", 340, [](lv_obj_t *in, Stage &) {
        battery(in, {.label = "Phone", .level = 34, .charging = true, .left = 3900});
        battery(in, {.label = "Lock", .level = 8});
    });
    add("power_meter", 400, [](lv_obj_t *in, Stage &) {
        power_meter(in, {.label = "Sun", .voltage = 13.42f, .current = 4.1f, .power = 55});
        power_meter(in, {.label = "Workshop", .voltage = 229.8f, .power = 1260, .energy = 8420, .block = true});
    });
    add("position", 270, [](lv_obj_t *in, Stage &) {
        position(in, {.label = "Aurora", .fix = Fix::Three, .satellites = 9, .latitude = 54.31872, .longitude = -10.14033, .form = PlaceForm::Minutes, .speed = 3.1f, .speed_unit = SpeedUnit::Kn, .course = 285});
    });
    group = "Near and far";
    add("distance", 330, [](lv_obj_t *in, Stage &) {
        distance(in, {.label = "Wall", .value = 2.36f, .near_at = 0.8f});
        distance(in, {.label = "Bumper", .value = 0.42f, .near_at = 0.8f, .unit = LengthUnit::Cm});
    });
    add("presence", 320, [](lv_obj_t *in, Stage &) {
        presence(in, {.label = "Office", .there = true, .since = "14:05"});
        presence(in, {.label = "Hall", .there = false});
        presence(in, {.label = "Attic"});
    });
    add("tank", 400, [](lv_obj_t *in, Stage &) {
        tank(in, {.label = "Water", .level = 63, .capacity = 120, .marks = {{25, "low"}, {90, "full"}}});
        tank(in, {.label = "Waste", .level = 91, .zones = {{0, 80, "", Tone::Primary}, {80, 101, "Empty it soon", Tone::Danger}}, .height = 130});
    });
    add("scale", 230, [](lv_obj_t *in, Stage &) { scale(in, {.label = "Flour", .weight = 482, .tare = 215, .on_tare = [] {}}); });
    add("pulse", 330, [](lv_obj_t *in, Stage &) {
        pulse(in, {.label = "Pulse", .rate = 64, .oxygen = 98});
        pulse(in, {.label = "Without a finger", .worn = false});
    });
    group = "Addresses and networks";
    add("ipv4_field", 290, [](lv_obj_t *in, Stage &stage) {
        ipv4_field(in, {.label = "DNS", .value = "8.8.8.8", .kind = Ipv4Kind::Private});
        const auto held = ipv4_field(in, {.label = "Address", .value = "192.168.1.10"});
        stage.focus(held.get(), 2, true);
    });
    add("ipv6_field", 420, [](lv_obj_t *in, Stage &stage) {
        ipv6_field(in, {.label = "Router", .value = "fe80::1"});
        const auto held = ipv6_field(in, {.label = "Address", .value = "2001:db8:85a3::8a2e:370:7348"});
        stage.focus(held.get(), 5, true);
    });
    add("prefix_field", 270, [](lv_obj_t *in, Stage &stage) {
        stage.turn_to(prefix_field(in, {.label = "Prefix"}).get(), 0);
        prefix_field(in, {.label = "Prefix", .family = net::Family::V6});
    });
    add("mask_field", 150, [](lv_obj_t *in, Stage &stage) { stage.focus(mask_field(in, {.label = "Subnet mask", .value = "255.255.252.0"}).get(), 0, true); });
    add("cidr_field", 330, [](lv_obj_t *in, Stage &stage) {
        const auto held = cidr_field(in, {.label = "Network", .value = "192.168.1.0/24"});
        cidr_field(in, {.label = "Lab", .value = "2001:db8:85a3::/48"});
        stage.focus(held.get(), 4, true);
    });
    add("port_field", 270, [](lv_obj_t *in, Stage &stage) {
        port_field(in, {.label = "Web", .value = 443, .names = true});
        const auto held = port_field(in, {.label = "Broker", .value = 1883, .names = true});
        stage.focus(held.get(), 1, true);
    });
    add("mac_field", 270, [](lv_obj_t *in, Stage &stage) {
        mac_field(in, {.label = "Printer", .value = "00:1a:2b:3c:4d:5e"});
        const auto held = mac_field(in, {.label = "Phone", .value = "da:a1:19:00:3f:07", .separator = '-'});
        stage.focus(held.get(), 0, true);
    });
    add("host_field", 290, [](lv_obj_t *in, Stage &stage) {
        host_field(in, {.label = "Time", .value = "time.example.com.internal.example"});
        const auto held = host_field(in, {.label = "Server", .value = "nas.home.arpa"});
        stage.focus(held.get(), 2, true);
    });
    add("signal", 150, [](lv_obj_t *in, Stage &) {
        lv_obj_t *line = in_a_row(in, 14);
        for (const int dbm : {-30, -55, -65, -80, -95}) {
            signal(line, {.dbm = dbm, .size = Size::Large});
        }
        line = in_a_row(in, 40);
        signal(line, {.dbm = -67, .shows_dbm = true});
        signal(line, {.known = false, .shows_dbm = true});
    });
    add("network_row", 330, [](lv_obj_t *in, Stage &stage) {
        section(in, "Networks");
        lv_obj_t *rows = card(in, {.gap = 0, .flush = true})->content();
        network_row(rows, {.name = "Attic", .dbm = -48, .secured = true, .in_use = true, .on_press = [] {}});
        const auto next = network_row(rows, {.name = "Garden house", .dbm = -71, .secured = true, .on_press = [] {}});
        network_row(rows, {.name = "Cafe", .dbm = -84, .on_press = [] {}});
        stage.turn_to(next.get(), 0);
    });
    add("field_states", 340, [](lv_obj_t *in, Stage &) {
        ipv4_field(in, {.label = "Router", .value = "8.8.8.8", .kind = Ipv4Kind::Private, .changed = true});
        port_field(in, {.label = "Port", .value = 80, .required = true, .changed = true, .now = "8080"});
        button(in, {.label = "Save", .size = Size::Small, .disabled = true, .why_disabled = "Router: Not private"});
    });
    group = "Colour";
    add("color_field", 290, [](lv_obj_t *in, Stage &stage) {
        color_field(in, {.label = "Text", .value = "#ffc93c"});
        const auto held = color_field(in, {.label = "Accent", .value = "#3d9bffcc", .alpha = true});
        stage.focus(held.get(), 2, true);
    });
    add("alpha_slider", 240, [](lv_obj_t *in, Stage &stage) {
        alpha_slider(in, {.label = "Shade", .color = 0xFF6F73, .value = 80});
        const auto held = alpha_slider(in, {.label = "Tint", .color = 0x3D9BFF, .value = 40});
        stage.focus(held.get(), 0, true);
    });
    add("channels", 300, [](lv_obj_t *in, Stage &stage) {
        const auto held = channels(in, {.label = "Glow", .value = "#ffc93ccc", .space = ColorSpace::Hsl, .alpha = true});
        stage.focus(held.get(), 1, true);
    });
    screen("color_picker_ring", [](lv_obj_t *root, Stage &stage) {
        const auto held = color_picker(root, {.label = "Accent", .hue = 200, .light = 55, .saturation = 70, .alpha = 80});
        lv_obj_center(held->obj());
        stage.focus(held.get(), 0, true);
        stage.press();
    });
    screen("color_picker_square", [](lv_obj_t *root, Stage &stage) {
        const auto held = color_picker(root, {.label = "Accent", .hue = 210, .light = 60, .saturation = 60, .alpha = 80, .layout = ColorLayout::Square});
        lv_obj_center(held->obj());
        stage.focus(held.get(), 0, true);
        stage.press();
    });
    screen("color_picker_sliders", [](lv_obj_t *root, Stage &stage) {
        const auto held = color_picker(root, {.label = "Accent", .hue = 210, .light = 60, .saturation = 60, .alpha = 80, .layout = ColorLayout::Sliders});
        lv_obj_center(held->obj());
        stage.focus(held.get(), 0, true);
    });
    add("swatches", 300, [](lv_obj_t *in, Stage &stage) {
        const auto some = swatches(in, {.label = "Paint", .colors = {{"#ff6f73", "Coral"}, {"#ffc93c", "Amber"}, {"#62e3a5", "Mint"}, {"#3d9bff", "Sky"}, {"#25164f", "Plum"}, {"#ffffff", "White"}}, .remember = 4});
        some->use("#ff8800");
        some->use("#3d9bff80");
        some->choose("#62e3a5");
        stage.turn_to(some.get(), 3);
    });
    add("color_well", 280, [](lv_obj_t *in, Stage &stage) {
        section(in, "Look");
        lv_obj_t *rows = card(in, {.gap = 0, .flush = true})->content();
        color_well(rows, {.label = "Accent", .value = "#3d9bff"});
        const auto next = color_well(rows, {.label = "Glow", .value = "#ffc93c80", .alpha = true});
        color_well(rows, {.label = "Ground", .value = "#17181e"});
        stage.turn_to(next.get(), 0);
    });
    screen("color_well_open", [](lv_obj_t *root, Stage &) { color_well(root, {.label = "Glow", .value = "#ffc93ccc", .alpha = true})->open(); });
    add("gradient_field", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = gradient_field(in, {.label = "Evening", .value = "#17181e 0%, #7a4dff 35%, #ff6f73 70%, #ffc93c 100%"});
        gradient_field(in, {.label = "Fade", .value = "#3d9bffff 0%, #3d9bff00 100%", .alpha = true});
        stage.focus(one.get(), 2, true);
    });
    screen("gradient_field_open", [](lv_obj_t *root, Stage &stage) {
        const auto one = gradient_field(root, {.label = "Evening", .value = "#17181e 0%, #ff6f73 60%, #ffc93c 100%"});
        stage.registry().operate("evening-color-2-is", {});
        (void)one;
    });
    group = "Text and codes";
    screen("keyboard", [](lv_obj_t *root, Stage &stage) {
        const auto keys = keyboard(root, {});
        lv_obj_center(keys->obj());
        stage.turn_to(keys.get(), 10);
    });
    add("text_field", 290, [](lv_obj_t *in, Stage &stage) {
        text_field(in, {.label = "Mail", .value = "ada@example", .kind = KeyLayout::Email, .validate = [](const std::string &text) { return Verdict{text.find("@example.") != std::string::npos, "Not complete"}; }});
        const auto held = text_field(in, {.label = "Room", .value = "Zo\xC3\xAB's attic"});
        stage.focus(held.get(), 4, true);
    });
    screen("text_field_keys", [](lv_obj_t *root, Stage &) { text_field(root, {.label = "Room", .value = "Zo\xC3\xAB's attic"})->type(5); });
    add("secret_field", 290, [](lv_obj_t *in, Stage &stage) {
        secret_field(in, {.label = "Shown", .value = "battery staple"})->show(true);
        const auto held = secret_field(in, {.label = "Held", .value = "hunter2"});
        stage.focus(held.get(), 2, true);
    });
    add("code_field", 280, [](lv_obj_t *in, Stage &stage) {
        code_field(in, {.label = "Again", .digits = 6})->wrong();
        const auto held = code_field(in, {.label = "Pairing code"});
        stage.focus(held.get(), 0, true);
        for (const int digit : {5, 1, 8}) {
            stage.turn(digit);
            stage.press();
        }
    });
    screen("search_field", [](lv_obj_t *root, Stage &stage) {
        const auto places = list(root, "", {{.label = "Living room", .icon = &icons::home}, {.label = "Bathroom", .icon = &icons::drop}, {.label = "Kitchen", .icon = &icons::flame},
                                            {.label = "Garden", .icon = &icons::sun}, {.label = "Bedroom", .icon = &icons::moon}}, {});
        const auto field = search_field(root, {.id = "search", .value = "room", .list = places, .width = 270});
        lv_obj_align(field->obj(), LV_ALIGN_TOP_MID, 0, 36);
        stage.turn(0);
    });
    add("hex_field", 420, [](lv_obj_t *in, Stage &stage) {
        hex_field(in, {.label = "Serial", .bytes = 4, .value = "00c0ffee"});
        const auto held = hex_field(in, {.label = "Key", .bytes = 16, .value = "8f14e45fceea167a5a36dedd4bea2543", .separator = ' ', .group = 2});
        stage.focus(held.get(), 5, true);
    });
    group = "For what can't be undone";
    static const char *const TERMS = "The boat is yours until Sunday. Bring it back with a full tank. Whoever scratches it tells the harbour master. Dogs are welcome, but not at the wheel. After dark nobody sails without lights.";
    add("hold_to_confirm", 260, [](lv_obj_t *in, Stage &stage) {
        const auto one = hold_to_confirm(in, {.label = "Delete the log", .icon = &icons::trash, .ms = 1100});
        hold_to_confirm(in, {.label = "Send it now", .tone = Tone::Primary})->activate(0);
        hold_to_confirm(in, {.label = "Sink it", .disabled = true});
        stage.turn_to(one.get(), 0);
        stage.press_down();
    });
    add("slide_to_confirm", 260, [](lv_obj_t *in, Stage &stage) {
        const auto one = slide_to_confirm(in, {.label = "Power off", .icon = &icons::power});
        const auto half = slide_to_confirm(in, {.label = "Cast off", .tone = Tone::Primary});
        slide_to_confirm(in, {.label = "Sink it", .disabled = true});
        stage.focus(half.get(), 0, true);
        stage.turn(6);
        (void)one;
    });
    add("read_first", 300, [](lv_obj_t *in, Stage &stage) {
        const auto one = read_first(in, {.title = "Before you sail", .text = TERMS, .button = "I agree"});
        stage.focus(one.get(), 0, true);
        stage.turn(1);
    });
    group = "Shaping sound";
    static const auto wave = [](int count, float turns, float fades) {
        std::vector<float> all;
        for (int i = 0; i < count; i++) {
            const float t = static_cast<float>(i) / static_cast<float>(count);
            all.push_back(expf(-fades * t) * (0.7f * sinf(6.2832f * turns * t) + 0.3f * sinf(6.2832f * turns * 2.7f * t)));
        }
        return all;
    };
    add("envelope", 260, [](lv_obj_t *in, Stage &stage) {
        const auto one = envelope(in, {.label = "Filter", .stages = envelopes::adsr(40, 400, 0.6f, 900)});
        stage.focus(one.get(), 1, true);
    });
    add("envelope_curves", 260, [](lv_obj_t *in, Stage &stage) {
        std::vector<EnvelopeStage> stages = envelopes::ad(3, 250);
        stages[0].curve = -0.5f, stages[1].curve = 0.8f;
        const auto one = envelope(in, {.label = "Kick", .stages = stages, .curves = true, .tone = Tone::Success});
        stage.focus(one.get(), 1, true);
        stage.press();
    });
    add("waveform", 260, [](lv_obj_t *in, Stage &stage) {
        const auto one = waveform(in, {.label = "Sample", .samples = wave(3000, 40, 3), .start = 5, .end = 85, .loop_from = 40, .loop_to = 65, .playhead = 22});
        stage.focus(one.get(), 1, true);
    });
    add("waveform_lfo", 210, [](lv_obj_t *in, Stage &) { waveform(in, {.label = "LFO", .shape = WaveShape::Triangle, .turns = 2, .playhead = 30, .tone = Tone::Success, .height = 110}); });
    add("scope", 230, [](lv_obj_t *in, Stage &) { scope(in, {.label = "Out", .samples = wave(400, 4, 0.2f), .trigger = 0}); });
    add("spectrum", 290, [](lv_obj_t *in, Stage &) {
        std::vector<float> levels, peaks;
        for (int i = 0; i < 60; i++) {
            const float x = static_cast<float>(i) / 59;
            levels.push_back(-18 - 60 * (x - 0.35f) * (x - 0.35f) * 2 - 9 * fabsf(sinf(static_cast<float>(i) * 0.9f)));
            peaks.push_back(levels.back() + 5);
        }
        spectrum(in, {.label = "Out", .levels = levels, .peaks = peaks});
    });
    group = "Playing";
    add("keys", 270, [](lv_obj_t *in, Stage &) { keys(in, {.label = "Keys", .held = {48, 52, 55}, .highlight = musical::notes_of(0, *musical::mode_named("major"))}); });
    add("step_sequencer", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = step_sequencer(in, {.label = "Beat", .rows = {{"", "Kick"}, {"", "Snare"}, {"", "Hat"}}, .length = 14,
                                             .on = {{"kick", 1}, {"kick", 5, true, 0.6f}, {"kick", 9}, {"kick", 13}, {"snare", 5}, {"snare", 13}, {"hat", 3, true, 0.4f}, {"hat", 7, true, 0.4f}, {"hat", 11, false, 0.4f}, {"hat", 15, true, 0.4f}}, .amounts = true, .playhead = 5, .on_length = [](int) {}});
        stage.turn_to(one.get(), 4);
    });
    add("piano_roll", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = piano_roll(in, {.label = "Bass", .notes = {{"", 48, 0, 1}, {"", 51, 1, 0.5f, 60}, {"", 55, 1.5f, 1.5f}, {"", 60, 4, 2, 120}, {"", 58, 6, 0.5f, 40}}, .playhead = 2.6f});
        stage.focus(one.get(), 2, true);
    });
    add("piano_roll_tools", 350, [](lv_obj_t *in, Stage &stage) {
        const auto one = piano_roll(in, {.label = "Lead", .notes = {{"a", 60, 0, 1, 90}, {"b", 63, 1, 0.5f, 60}, {"c", 67, 1.5f, 1, 120}, {"d", 65, 2.5f, 0.5f, 70}, {"e", 70, 3, 1, 100}, {"f", 58, 2, 1, 40}}, .length = 8, .playhead = 1.8f, .loop_from = 1, .loop_to = 3, .zoom = 2, .zoom_notes = 1.5f, .view_notes = 56, .selected = {"b", "c", "d"}, .velocities = true, .tools = true, .height = 150});
        stage.turn_to(one.get(), 7);
    });
    add("clip_grid", 350, [](lv_obj_t *in, Stage &stage) {
        const auto one = clip_grid(in, {.label = "Set", .tracks = {{"", "Drums"}, {"", "Bass"}, {"", "Keys"}}, .scenes = {{"", "Intro"}, {"", "Verse"}, {"", "Drop"}},
                                        .clips = {{"drums", "intro", "", ClipState::Stopped}, {"drums", "verse", "", ClipState::Playing}, {"drums", "drop", "", ClipState::Queued}, {"bass", "verse", "", ClipState::Playing, 0xFFC93C}, {"bass", "drop", "", ClipState::Stopped, 0xFFC93C}, {"keys", "drop", "", ClipState::Recording}},
                                        .can_record = true, .on_scene = [](const std::string &) {}, .on_stop = [](const std::string &) {}});
        stage.turn_to(one.get(), 4);
    });
    add("scale_chooser", 330, [](lv_obj_t *in, Stage &) { scale_chooser(in, {.label = "Scale", .root = 2, .mode = "dorian"}); });
    group = "Mixing";
    add("mixer_strip", 380, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *row = in_a_row(in, 14);
        const auto nothing = [](auto) {};
        const auto one = mixer_strip(row, {.label = "Drums", .level = -6, .pan = -20, .left = -9, .right = -12, .peak_left = -4, .peak_right = -7, .length = 130, .on_level = nothing, .on_pan = nothing, .on_mute = nothing, .on_solo = nothing, .on_arm = nothing});
        mixer_strip(row, {.label = "Bass", .level = -10, .mute = true, .left = -60, .right = -60, .length = 130, .on_level = nothing, .on_pan = nothing, .on_mute = nothing, .on_solo = nothing, .on_arm = nothing});
        mixer_strip(row, {.label = "Keys", .level = 0, .pan = 35, .solo = true, .arm = true, .left = 2, .right = -3, .peak_left = 5, .clip_left = true, .length = 130, .on_level = nothing, .on_pan = nothing, .on_mute = nothing, .on_solo = nothing, .on_arm = nothing});
        (void)one, (void)stage;
    });
    add("stereo_meter", 200, [](lv_obj_t *in, Stage &) {
        stereo_meter(in, {.label = "Out", .left = -14, .right = -5, .peak_left = -8, .peak_right = 1, .clip_right = true, .correlation = 0.7f});
    });
    add("stereo_meter_upright", 270, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 30);
        stereo_meter(row, {.label = "Main", .left = -20, .right = -2, .peak_left = -11, .upright = true, .length = 150});
        stereo_meter(row, {.label = "Taken away", .left = -7, .peak_left = -11, .min = -24, .max = 0, .hangs = true, .upright = true, .length = 150});
        stereo_meter(row, {.label = "Mono", .left = -9, .upright = true, .ruler = false, .length = 150});
    });
    add("pickup", 330, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 10);
        fader(row, {.label = "Volume", .value = 70, .length = 220, .pickup = 25});
        fader(row, {.label = "Bend", .value = 0, .min = -100, .max = 100, .length = 220, .fill = FillFrom::Zero, .sprung = true, .marks = {{0}}});
        dial(row, {.label = "Cutoff", .value = 30, .size = 150, .pickup = 80});
    });
    add("unknown", 330, [](lv_obj_t *in, Stage &) {        // The control in the hand is there, too, and has nowhere to go
        lv_obj_t *row = in_a_row(in, 10);
        fader(row, {.label = "Heater", .value = {}, .length = 180, .pickup = 25});
        mixer_strip(row, {.label = "Drums", .level = {}, .left = -20, .right = -14, .length = 140, .on_mute = [](bool) {}});
        dial(row, {.label = "Mix", .value = {}, .size = 130});
    });
    add("not_known", 330, [](lv_obj_t *in, Stage &) {
        slider(in, {.label = "Heat", .value = {}, .min = 5, .max = 30, .unit = "\xC2\xB0"});
        stepper(in, {.label = "Way", .value = {}, .units = {{.label = "km"}, {.label = "mi", .factor = 1.609344f}}});
        toggle(in, {.label = "Pump", .on = {}, .width = FILL});
    });
    group = "Words and parts";
    add("places", 400, [](lv_obj_t *in, Stage &stage) {     // As a remote control has them: where each is on its way, and the app's words for that. It hasn't said any for the decay yet
        const auto one = envelope(in, {.label = "Amp", .stages = {{.id = "attack", .level = 1, .fixed = true, .place = 0.2f, .time_says = {{0.2f, "4.6 ms"}}}, {.id = "decay", .place = 0.45f, .time_says = {{0.44f, "142 ms"}}}, {.id = "sustain", .level = 0.7f, .level_says = {{0.7f, "-3.1 dB"}}}, {.id = "release", .level = 0, .fixed = true, .place = 0.5f, .time_says = {{0.5f, "224 ms"}}}}, .height = 120});
        range_slider(in, {.label = "Band", .low = 40, .high = 150, .max = 200, .low_says = {{40, "80 Hz"}}, .high_says = {{150, "3.6 kHz"}}});
        stage.focus(one.get(), 1, true);
    });
    add("places_of_a_strip", 330, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *row = in_a_row(in, 24);
        const auto nothing = [](auto) {};
        const auto one = mixer_strip(row, {.label = "Drums", .level = 0.82f, .min = 0, .max = 1, .level_steps = 200, .pan = 40, .pan_min = 0, .pan_max = 127, .pan_middle = 64, .left = 0.6f, .right = 0.5f, .length = 110, .on_level = nothing, .on_pan = nothing, .on_mute = nothing, .level_says = {{0.82f, "-5.9 dB"}}});
        mixer_strip(row, {.label = "Bass", .level = 0.4f, .min = 0, .max = 1, .level_steps = 200, .pan = 0.3f, .pan_min = -1, .pan_max = 1, .pan_step = 0.01f, .length = 110, .on_level = nothing, .on_pan = nothing, .on_mute = nothing});
        fader(row, {.label = "Send", .value = 60, .max = 200, .length = 170, .says = {{60, "-12 dB"}}, .only_says = true});
        (void)one, (void)stage;
    });
    add("one_part_dim", 380, [](lv_obj_t *in, Stage &stage) {
        const auto one = range_slider(in, {.label = "Band", .low = 25, .high = 70, .unit = "%", .disabled_parts = {{"low", "Fixed"}}});
        transport(in, {.on_previous = [] {}, .on_next = [] {}, .tempo = 124, .on_tempo = [](float) {}, .disabled_parts = {{"tempo", "Follows the clock"}, {"next", "Nothing comes after it"}}});
        stage.focus(one.get(), 0, true);
    });
    add("dim_day", 380, [](lv_obj_t *in, Stage &) {
        weekdays(in, {.label = "Alarm", .days = {"monday", "tuesday", "friday"}, .disabled_parts = {{"monday", "A holiday"}, {"sunday"}}});
    });
    add("dim_in_a_picture", 440, [](lv_obj_t *in, Stage &) {
        envelope(in, {.label = "Amp", .height = 100, .disabled_parts = {{"attack", "Set by the patch"}, {"sustain"}}});
    });
    add("dim_channel", 360, [](lv_obj_t *in, Stage &) {
        channels(in, {.label = "Lamp", .value = "#3D9BFF", .disabled_parts = {{"green", "Broken"}}});
    });
    add("dim_beside_each_other", 380, [](lv_obj_t *in, Stage &) {
        lv_obj_t *row = in_a_row(in, 20);
        const auto nothing = [](auto) {};
        mixer_strip(row, {.label = "Drums", .level = -6, .length = 110, .on_level = nothing, .on_pan = nothing, .on_mute = nothing, .on_solo = nothing, .disabled_parts = {{"pan", "Mono"}, {"solo"}}});
        time_picker(row, {.hour = 7, .minute = 30, .disabled_parts = {{"hour", "Only the minutes"}}});
    });
    add("dim_way", 330, [](lv_obj_t *in, Stage &stage) {    // It goes up and down, and not to the side
        const auto one = pad(in, {.label = "Head", .x = 20, .y = 30, .size = 200, .disabled_parts = {{"x", "Locked"}}});
        stage.focus(one.get(), 0, true);
    });
    add("face_down", 330, [](lv_obj_t *in, Stage &) {       // Nobody was told which they are
        card_hand(in, {.label = "Hand", .cards = {{"", "7H"}, {"", "", false}, {"", "", false}}, .size = 96});
    });
    group = "Surfaces";
    screen("note_lanes", [](lv_obj_t *root, Stage &) {      // Over keys with the same two notes and the same width
        lv_obj_t *in = in_a_column(root, 0);
        lv_obj_set_width(in, 354), lv_obj_center(in);
        note_lanes(in, {.label = "Aurora", .notes = {{"", 48, 1, 1, LaneHand::Left, LaneState::Due}, {"", 55, 1, 1, LaneHand::Left, LaneState::Due}, {"", 64, 1.5f, 0.5f, LaneHand::Right}, {"", 67, 2, 0.5f, LaneHand::Right}, {"", 66, 2.5f, 0.5f, LaneHand::Right}, {"", 72, 3, 1.5f, LaneHand::Right}, {"", 50, 3, 1, LaneHand::Left},
                                                      {"", 60, 1, 0.9f, LaneHand::Right, LaneState::Hit}, {"", 70, 0.9f, 0.9f, LaneHand::Right, LaneState::Missed}, {"", 58, 4, 1, LaneHand::Left}}, .time = 1.2f, .height = 200});
        keys(in, {.least_octave = 0, .most_octave = 0, .held = {48, 55, 60}, .height = 110});
    });
    add("mpe_keys", 300, [](lv_obj_t *in, Stage &) {
        const auto one = mpe_keys(in, {.label = "Keybed", .highlight = musical::notes_of(0, *musical::mode_named("major"))});
        one->finger_down({1, 0.1f, 0.25f, 0.9f, 0.8f}), one->finger_move({1, 0.12f, 0.52f, 0.9f});       // Above the name of its key
        one->finger_down({2, 0.37f, 0.35f, 0.4f}), one->finger_move({2, 0.6f, 0.45f, 0.45f});
        one->finger_down({3, 0.84f, 0.2f});
    });
    add("xy_field", 370, [](lv_obj_t *in, Stage &stage) {
        const auto one = xy_field(in, {.label = "Timbre", .targets = {{.label = "Cutoff", .value = 1200, .min = 20, .max = 20000, .unit = "Hz", .marks = {{100, "100"}, {1000, "1k"}, {10000, "10k"}}, .scale = ScaleKind::Log}, {.label = "Pan", .value = 28, .min = -50, .max = 50, .marks = {{0, "Middle"}}}, {.label = "Drive", .value = 30}}, .size = 200});
        stage.focus(one.get(), 0, true);
    });
    add("xyz_surface", 350, [](lv_obj_t *in, Stage &) {
        std::vector<SurfacePad> pads;
        for (int i = 0; i < 16; i++) {
            pads.push_back({.lit = i == 1 || i == 6 || i == 11, .color = i == 11 ? std::optional<uint32_t>(0xFFC93C) : std::nullopt, .note = 48 + 12 - i / 4 * 4 + i % 4});
        }
        const auto one = xyz_surface(in, {.label = "Pads", .pads = pads, .height = 270});
        one->finger_down({1, 0.13f, 0.4f, 0.15f}), one->finger_down({2, 0.62f, 0.62f, 1.0f}), one->finger_down({3, 0.88f, 0.12f});
    });
    add("xyz_faders", 350, [](lv_obj_t *in, Stage &stage) {
        const auto one = xyz_surface(in, {.label = "Sends", .mode = SurfaceMode::Faders, .faders = {{.label = "Hall", .value = 0.7f}, {.label = "Echo", .value = 0.35f}, {.label = "Chorus", .value = 0.9f, .color = 0xFFC93C}, {.label = "Drive"}}, .height = 270});
        stage.focus(one.get(), 1, true);
    });
    add("xyz_drums", 350, [](lv_obj_t *in, Stage &) {
        const auto one = xyz_surface(in, {.label = "Kit", .mode = SurfaceMode::Drums, .pads = {{.id = "snare", .lit = true}}, .height = 270});
        one->finger_down({1, 0.5f, 0.15f, 0.8f});
    });
    group = "Cards";
    screen("playing_card", [](lv_obj_t *root, Stage &) {
        lv_obj_t *in = in_a_row(root, 12);
        lv_obj_set_width(in, 380), lv_obj_center(in);
        for (const char *one : {"QH", "9S", "6D", "10C", "JOKER-RED"}) {
            playing_card(in, {.card = one});
        }
        playing_card(in, {.card = "AS", .face_up = false});
    });
    add("card_hand", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = card_hand(in, {.label = "Hand", .cards = {{"", "3S"}, {"", "7H"}, {"", "8H"}, {"", "JD"}, {"", "KC"}, {"", "AS"}, {"", "5C", false}}});
        stage.turn_to(one.get(), 2);
    });
    add("card_row", 320, [](lv_obj_t *in, Stage &stage) {
        const auto one = card_hand(in, {.label = "Throw away", .cards = {{"", "2S"}, {"", "9H"}, {"", "QD"}, {"", "4C"}, {"", "10S"}}, .fan = false, .picks = true, .picked = {"card-2", "card-4"}, .most = 3});
        stage.turn_to(one.get(), 3);
    });
    add("card_pile", 230, [](lv_obj_t *in, Stage &stage) {
        lv_obj_t *row = in_a_row(in, 14);
        const auto one = card_pile(row, {.label = "Stock", .count = 23, .size = 96, .on_press = [] {}});
        card_pile(row, {.label = "Waste", .count = 4, .top = "KH", .face_up = true, .size = 96});
        card_pile(row, {.label = "Hearts", .size = 96, .on_press = [] {}});
        stage.turn_to(one.get(), 0);
    });
    group = "Notes and messages";
    add("note_field", 280, [](lv_obj_t *in, Stage &stage) {
        const auto one = note_field(in, {.label = "Root", .value = 61});
        note_field(in, {.label = "Split", .value = 70, .max = 64, .flats = true});
        stage.focus(one.get(), 0, true);
    });
    add("midi_monitor", 290, [](lv_obj_t *in, Stage &) {
        midi_monitor(in, {.label = "MIDI in", .events = {{MidiKind::Start}, {MidiKind::NoteOn, 1, 61, 100}, {MidiKind::Control, 1, 74, 64}, {MidiKind::Bend, 2, 0, -1200}, {MidiKind::NoteOff, 1, 61, 0}, {MidiKind::Program, 10, 4}}});
    });
    add("asks", 330, [](lv_obj_t *in, Stage &stage) {
        const auto one = hold_to_confirm(in, {.label = "Delete the log", .icon = &icons::trash});
        slide_to_confirm(in, {.label = "Power off", .icon = &icons::power});
        stage.click(*one);
    });
    add("learning", 330, [](lv_obj_t *in, Stage &) {
        slider(in, {.label = "Cutoff", .value = 40, .learning = true});
        lv_obj_t *row = in_a_row(in, 20);
        dial(row, {.label = "Drive", .value = 35, .size = 130, .endless = true, .learning = true});
        cell(row, {.label = "Kick", .on = true, .amount = 1, .learning = true});
        toggle(in, {.label = "Hold", .width = FILL, .learning = true});
    });
    group = "Music";
    add("transport_sequencer", 350, [](lv_obj_t *in, Stage &stage) {
        const auto one = transport(in, {.playing = true, .on_previous = [] {}, .on_next = [] {}, .on_stop = [] {}, .record = true, .loop = true, .on_record = [](bool) {}, .on_loop = [](bool) {}, .on_metronome = [](bool) {}, .tempo = 124, .on_tempo = [](float) {}, .clock = [] { return static_cast<int64_t>(0); }, .position = 4440});
        stage.focus(one.get(), 7, true);
    });
    add("transport_loop", 270, [](lv_obj_t *in, Stage &stage) {
        const auto one = transport(in, {.loop = true, .on_loop = [](bool) {}, .loop_from = 0, .loop_to = 7680, .on_loop_ends = [](int, int) {}});
        stage.focus(one.get(), 3, true);
    });
    add("transport", 130, [](lv_obj_t *in, Stage &) { transport(in, {.playing = true, .on_previous = [] {}, .on_next = [] {}}); });
    screen("now_playing", [](lv_obj_t *root, Stage &) {
        now_playing(root, {.title = "Night Drive", .artist = "The Lanterns", .seconds = 230, .at = 84, .on_seek = [](float) {},
                           .transport = {.playing = true, .on_previous = [] {}, .on_next = [] {}}});
    });
    return all;
}
