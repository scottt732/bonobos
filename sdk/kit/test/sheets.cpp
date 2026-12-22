// Draws every component in every skin: run.sh pictures
#include <functional>
#include <string>
#include <vector>
#include "kit/controls.hpp"
#include "kit/values.hpp"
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
    return all;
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
    return 0;
}
