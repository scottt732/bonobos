#pragma once

// Four whole pages of the kit's catalogue, for what has no example of its own: many of its things on one page. What is in
// them is a copy of the kit's test/pages.hpp, except that the marquee has the clock of LVGL. The class makes what is on a page, and
// doesn't write down how, as the kit's own does.
#include "specimens.hpp"

class Pages {
public:
    using Fill = std::function<void()>;
    explicit Pages(lv_obj_t *root) : _in(root) {}
    void page(PageOptions options, const Fill &fill) { inside(arx::page(_in, std::move(options))->content(), fill); }
    // In parts, as the options of all that one function makes are on its stack together
    void page(PageOptions options, std::initializer_list<void (*)(Pages &)> parts)
    {
        page(std::move(options), [&] {
            for (const auto part : parts) {
                part(*this);
            }
        });
    }
    void add(CardOptions options, const Fill &fill) { inside(arx::card(_in, std::move(options))->content(), fill); }
    void add(MarqueeOptions options) { marquee(_in, std::move(options)); }
    void add(ReadingOptions options) { reading(_in, std::move(options)); }
    void add(LineChartOptions options) { line_chart(_in, std::move(options)); }
    void add(BarChartOptions options) { bar_chart(_in, std::move(options)); }
    void add(SparklineOptions options) { sparkline(_in, std::move(options)); }
    void add(SliderOptions options) { slider(_in, std::move(options)); }
    void add(NumberOptions options) { number(_in, std::move(options)); }
    void add(StepperOptions options) { stepper(_in, std::move(options)); }
    void add(SwitchOptions options) { toggle(_in, std::move(options)); }
    void add(FaderOptions options) { fader(_in, std::move(options)); }
    void add(EnvelopeOptions options) { envelope(_in, std::move(options)); }
    void add(XyFieldOptions options) { xy_field(_in, std::move(options)); }
    void add(RangeSliderOptions options) { range_slider(_in, std::move(options)); }
    void add(MixerStripOptions options) { mixer_strip(_in, std::move(options)); }
    void add(TransportOptions options) { transport(_in, std::move(options)); }
    void add(CellOptions options) { cell(_in, std::move(options)); }
    void add(CardHandOptions options) { card_hand(_in, std::move(options)); }
    void add(PlayingCardOptions options) { playing_card(_in, std::move(options)); }
    void add(PadOptions options) { pad(_in, std::move(options)); }
    void add(TimeOptions options) { time_picker(_in, std::move(options)); }
    void add(WeekdaysOptions options) { weekdays(_in, std::move(options)); }
    void add(ChannelsOptions options) { channels(_in, std::move(options)); }
    void add(ColorOptions options) { color_picker(_in, std::move(options)); }

private:
    void inside(lv_obj_t *in, const Fill &fill)
    {
        lv_obj_t *before = std::exchange(_in, in);
        fill();
        _in = before;
    }
    lv_obj_t *_in;
};

static const auto NOTHING = [](auto &&...) {};

inline void readings(Pages &r)
{
    r.page({.title = "Boathouse"}, [&] {
        r.add(MarqueeOptions{.text = "The harbour office says that there will be a storm in the evening, so take the boats in", .align = Align::Center, .clock = [] { return static_cast<int64_t>(lv_tick_get()); }});
        r.add(ReadingOptions{.label = "Room", .value = 21.46f, .step = 0.5f, .unit = "\xC2\xB0" "C", .past = {19, 19.5f, NAN, 20, 21.5f}});
        r.add(ReadingOptions{.label = "Door", .text = "Open", .past = {NAN, NAN}}), r.add(ReadingOptions{.label = "Damp", .unit = "%", .past = {61}, .tone = Tone::Warning, .width = NATURAL}), r.add(ReadingOptions{});
        r.add(LineChartOptions{.label = "Cellar", .points = {{"8:00", 11}, {"", NAN}, {"9:00", 14}, {"", 13}, {"10:00", NAN}}, .unit = "\xC2\xB0", .on_change = NOTHING});
        r.add(LineChartOptions{.label = "Heat", .points = {{"Mon"}, {"Tue"}, {"Wed"}}, .series = {{.label = "Inside", .values = {20, 21, 21.5f}, .step = 0.5f}, {.label = "Outside", .values = {3, NAN, 12}, .tone = Tone::Success}, {.values = {40, 45}, .unit = "%"}}, .point = 1, .unit = "\xC2\xB0", .own_scales = true, .on_change = NOTHING});
        r.add(BarChartOptions{.label = "Rain", .points = {{"Mon", NAN}, {"Tue", NAN}}, .on_change = NOTHING});
        r.add(SparklineOptions{.label = "Wind", .values = {3, NAN, 5, NAN, 4, 6}, .least_step = 0.5f}), r.add(SparklineOptions{.label = "Sun", .values = {NAN, NAN}, .bars = true});
    });
}

inline void nobody_knows(Pages &r)
{
    r.page({.title = "Boiler"}, [&] {
        r.add(SliderOptions{.label = "Heat", .value = {}, .min = 5, .max = 30, .step = 0.5f, .unit = "\xC2\xB0", .on_change = NOTHING, .default_value = 20, .must_reach = true});
        r.add(NumberOptions{.label = "Cups", .value = {}, .on_change = NOTHING}), r.add(StepperOptions{.label = "Way", .value = {}, .units = {{.label = "km"}, {.label = "mi", .factor = 1.609344f}}, .on_change = NOTHING});
        r.add(SwitchOptions{.label = "Pump", .on = {}, .on_change = NOTHING, .reset_to = false}), r.add(SwitchOptions{.label = "Light", .on = {}, .on_change = NOTHING, .disabled = true, .why_disabled = "No power"});
        r.add(FaderOptions{.label = "Oven", .value = 180, .max = 250, .unit = "\xC2\xB0", .takes_hold = TakesHold::Scaled, .on_change = NOTHING, .scale = ScaleKind::Even, .steps = 50, .must_reach = true});
        r.add(CardOptions{.title = "Cellar", .disabled = true, .why_disabled = "Locked"}, [&] { r.add(SwitchOptions{.label = "Lamp", .on_change = NOTHING}), r.add(ReadingOptions{.label = "Water", .value = 3, .unit = "cm"}); });
    });
}

// A remote control: it knows where each control is on its way, and has words of its own for that
inline void remote(Pages &r)
{
    r.page({.title = "Remote"}, {
        [](Pages &r) {
            r.add(EnvelopeOptions{.label = "Amp", .stages = {{.id = "attack", .level = 1, .fixed = true, .place = 0.2f, .default_place = 0.1f, .time_says = {{0.2f, "4.6 ms"}}}, {.id = "decay", .place = 0.45f, .time_says = {{0.44f, "142 ms"}}}, {.id = "sustain", .level = 0.7f, .level_steps = 127, .level_says = {{0.7f, "-3.1 dB"}}}, {.id = "release", .level = 0, .fixed = true, .place = 0.5f}}, .on_change = NOTHING});
            r.add(XyFieldOptions{.label = "Filter", .targets = {{.id = "cutoff", .label = "Cutoff", .value = 0.6f, .max = 1, .scale = ScaleKind::Even, .steps = 200, .says = {{0.6f, "1.3 kHz"}}}, {.id = "peak", .label = "Peak", .value = 0.2f, .max = 1, .scale = ScaleKind::Even, .steps = 200, .says = std::vector<Said>()}}, .can_choose = false, .on_change = NOTHING});
        },
        [](Pages &r) {
            r.add(RangeSliderOptions{.label = "Band", .low = 40, .high = 150, .max = 200, .on_change = NOTHING, .low_says = {{40, "80 Hz"}}, .high_says = {{149, "3.5 kHz"}}});
        },
        [](Pages &r) {
            r.add(MixerStripOptions{.label = "Drums", .level = 0.82f, .min = 0, .max = 1, .level_steps = 200, .pan = 64, .pan_min = 0, .pan_max = 127, .pan_middle = 64, .left = 0.6f, .on_level = NOTHING, .on_pan = NOTHING, .level_says = {{0.82f, "-5.9 dB"}}});
        },
        [](Pages &r) {
            r.add(MixerStripOptions{.label = "Bass", .level = 0.5f, .min = 0, .max = 1, .level_steps = 50, .pan = -0.3f, .pan_min = -1, .pan_max = 1, .pan_step = 0.01f, .on_level = NOTHING, .on_pan = NOTHING, .pan_says = {{-0.3f, "30% left"}}});
            r.add(TransportOptions{.on_play = NOTHING, .tempo = 60, .slowest = 0, .fastest = 200, .on_tempo = NOTHING, .tempo_says = {{60, "120.0"}}, .position = 960});
        },
        [](Pages &r) {
            r.add(CellOptions{.label = "Echo", .on = true, .amount = 0.5f, .on_change = NOTHING, .on_amount = NOTHING, .amount_says = {{0.5f, "-6 dB"}}});
            r.add(SliderOptions{.label = "Glide", .value = 89, .max = 200, .on_change = NOTHING, .says = {{88, "5 ms"}}, .only_says = true}), r.add(NumberOptions{.label = "Voices", .value = 3, .max = 8, .on_change = NOTHING, .says = {{3, "Three"}}, .only_says = true});
            r.add(CardHandOptions{.label = "Hand", .cards = {{"", "7H"}, {"", "", false}}, .on_play = NOTHING}), r.add(PlayingCardOptions{.label = "Trump", .face_up = false});
        },
    });
}

// Parts that can't be changed now, each with its reason
inline void dim_parts(Pages &r)
{
    r.page({.title = "Some of it"}, {
        [](Pages &r) {
            r.add(EnvelopeOptions{.label = "Amp", .stages = {{.id = "attack", .time = 10, .level = 0.9f}, {.id = "release", .time = 300, .level = 0, .fixed = true}}, .on_change = NOTHING, .disabled_parts = {{"attack", "Set by the patch"}, {"release"}}});
        },
        [](Pages &r) {
            r.add(XyFieldOptions{.label = "Filter", .targets = {{.label = "Cutoff", .value = 40}, {.label = "Peak", .value = 20}}, .can_choose = false, .on_change = NOTHING, .disabled_parts = {{"cutoff", "Follows the keys"}}}), r.add(PadOptions{.label = "Head", .on_change = NOTHING, .disabled_parts = {{"y", "Locked"}}});
        },
        [](Pages &r) {
            r.add(RangeSliderOptions{.label = "Band", .on_change = NOTHING, .disabled_parts = {{"high", "Fixed"}}}), r.add(MixerStripOptions{.label = "Drums", .on_level = NOTHING, .on_pan = NOTHING, .on_mute = NOTHING, .on_solo = NOTHING, .disabled_parts = {{"level", "Automated"}, {"solo"}}});
        },
        [](Pages &r) {
            r.add(TransportOptions{.on_previous = NOTHING, .on_next = NOTHING, .tempo = 120, .on_tempo = NOTHING, .disabled_parts = {{"previous", "It is the first"}, {"tempo", "Follows the clock"}}}), r.add(CellOptions{.label = "Echo", .on_change = NOTHING, .on_amount = NOTHING, .disabled_parts = {{"amount", "Not on this one"}}});
        },
        [](Pages &r) {
            r.add(TimeOptions{.label = "Alarm", .hour = 7, .on_change = NOTHING, .disabled_parts = {{"minute", "Whole hours only"}}}), r.add(WeekdaysOptions{.label = "Days", .days = {"monday"}, .on_change = NOTHING, .disabled_parts = {{"sunday", "Never on Sundays"}}});
            r.add(ChannelsOptions{.label = "Lamp", .value = "#FF8800", .alpha = true, .on_change = NOTHING, .disabled_parts = {{"alpha", "It has none"}}}), r.add(ColorOptions{.label = "Wall", .hue = 30, .on_change = NOTHING, .disabled_parts = {{"hue", "Warm only"}}});
        },
    });
}

inline void add_pages(std::vector<Specimen> &all)
{
    const auto add = [&](const char *name, void (*fill)(Pages &)) {
        all.push_back({name, "Pages", 466, 466, false, true, [fill](lv_obj_t *root, Stage &) {
            Pages in(root);
            fill(in);
        }});
    };
    add("readings", readings);
    add("nobody_knows", nobody_knows);
    add("remote", remote);
    add("dim_parts", dim_parts);
    // The kit's examples only show it closed, behind a select or a menu
    all.push_back({"chooser", "Pages", 466, 466, false, true, [](lv_obj_t *, Stage &stage) {
        static const char *const places[] = {"Home", "Work", "Harbour"};
        chooser(stage, {.id = "place", .list = {.title = "Where to", .count = 3, .item = [](int i) { return ListItem{.label = places[i]}; }, .focused = 1}});
    }});
}
