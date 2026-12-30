#pragma once

#include <optional>
#include "measures.hpp"
#include "series.hpp"
#include "values.hpp"

// Values as pictures. series.hpp has what needs no screen
namespace arx {

struct Point {
    std::string label{};            // What it stands for, such as a day
    float value = 0;                // What isn't a number is a hole: nobody knew it then
    std::string id{};               // Made from the label if left out
};

// One of several lines of a chart
struct ChartSeries {
    std::string label{};            // What it is. In the legend, and to others
    std::vector<float> values{};    // One for each point, the oldest first. What isn't a number, or isn't there, is a hole
    std::optional<Tone> tone{};     // Its colour. Left out: by its place among them, share_color(). They differ in how the line is drawn as well: series::STROKES_OF
    float step = 0;                 // How exact its values are written. 0: as the chart
    std::string unit{};             // Left out: that of the chart
    Maybe least_step{};             // Left out: that of the chart
};

// What charts share. It has a place for the dial: a press holds it, and turning goes from point to point, whose value stands across from
// the label. To others it is a list of its points, and which one is focused is the one that it is on. It is on the last one until somebody
// goes elsewhere, and then stays on that by its id. A hole is a point as any other: it can be gone to, and says that nobody knew it. No line goes through one
class Chart : public Component {
public:
    const std::vector<Point> &points() const { return _points; }
    void set_points(std::vector<Point> points);         // Doesn't call back
    int point() const { return _at; }                   // The one it is on. -1 if there is none
    void show(int point);                               // Doesn't call back
    void place(int point);                              // The same, whatever a finger does
    int stops() const override { return _points.empty() ? 0 : 1; }
    bool holds() const override { return true; }
    bool lets_go_by_itself() const override { return false; }
    void turned(int steps) override;
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;                 // "Heat: 12 points, from 3 to 41, last 38, 2 not known"

protected:
    struct About {
        float min, max, step;
        std::string unit;
        Tone tone;
        int height;
        bool bars;
    };
    Chart(lv_obj_t *parent, std::string id, std::string label, std::vector<Point> points, int point, int width, About about, std::function<void(int)> on_change);
    virtual void paint_points(Painter &p, Box box, const series::Scale &scale) = 0;
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return theme().metrics.tiny ? 0 : LV_MIN(theme().card_radius(), theme().px(16)); }
    Result perform(const std::string &id, const Operation &operation) override;
    int x_of(Box box, int point) const;                 // Its middle
    int y_of(Box box, const series::Scale &scale, float value) const;
    uint32_t color() const;
    About _about;
    // Several lines. Then the points only say what they stand for
    int lines() const { return LV_MAX(1, static_cast<int>(_series.size())); }
    std::vector<float> values(int line) const;          // As many as there are points
    uint32_t color(int line) const;
    series::Scale scale(int line) const;                // Of all of them, or of this one if each has its own
    std::vector<ChartSeries> _series{};
    Maybe _least_step{};
    bool _own_scales = false;
    bool apart() const { return _own_scales && _series.size() > 1; }
    void fit_points(std::vector<Point> &points) const;  // As many as the longest of them has
    void paint_dot(Painter &p, series::Dot dot, int x, int y, int radius, uint32_t color) const;

private:
    std::string words_of(int point, bool read) const;   // "Mon: 12". `read`: for who hears it
    std::string name_of(int line) const;
    std::string text(int line, float value, bool read) const;
    int legend() const;                                 // How high it is
    void paint_legend(Painter &p) const;
    Box plot(const series::Scale &scale) const;
    int head() const;
    void go(int point);                                 // From a person: calls back
    std::vector<Point> _points;
    std::function<void(int)> _on_change;
    int _at = -1;
    bool _moved = false;                                // Somebody went to it. Otherwise it is on whichever is the last
};

struct LineChartOptions {
    std::string label{};                                // Above it, with the value of the point that it is on
    std::string id{};
    std::vector<Point> points{};
    std::vector<ChartSeries> series{};                  // Several lines, each with its values. Then the points only say what they stand for, and may be left out
    int point = -1;                                     // The one that it is on. -1: the last
    float min = 0, max = 0;                             // The ends of its scale. The same: round ones around the values
    float step = 1;                                     // How exact values are written: 0.5 gives 21.5
    Maybe least_step{};                                 // The values' own smallest step: without `min` and `max` the scale is never shorter than ten of these, so what hardly changes looks so
    std::string unit{};
    bool own_scales = false;                            // Each of several lines goes from its own lowest value to its own highest, such as for °C beside %. Then no numbers stand beside them
    bool filled = false;                                // Below the line, too. Not with several
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;                                     // Of the picture. 0: 150 pixels on a 466 pixel screen
    std::function<void(int)> on_change{};               // A person went to another point
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class LineChart final : public Chart {
public:
    LineChart(lv_obj_t *parent, LineChartOptions options);
    const std::vector<ChartSeries> &series() const { return _series; }
    void set_series(std::vector<ChartSeries> series, std::vector<Point> points = {});       // Both at once, as one goes with the other. Doesn't call back

protected:
    void paint_points(Painter &p, Box box, const series::Scale &scale) override;

private:
    void paint_line(Painter &p, int line, Box box, const series::Scale &scale) const;
    bool _filled;
};
Ref<LineChart> line_chart(lv_obj_t *parent, LineChartOptions options);

struct BarChartOptions {
    std::string label{};
    std::string id{};
    std::vector<Point> points{};
    int point = -1;
    float min = 0, max = 0;                             // 0 is always on it if they are left out, as a bar is as long as its value
    float step = 1;
    std::string unit{};
    Tone tone = Tone::Primary;
    int width = FILL;
    int height = 0;
    std::function<void(int)> on_change{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class BarChart final : public Chart {
public:
    BarChart(lv_obj_t *parent, BarChartOptions options);

protected:
    void paint_points(Painter &p, Box box, const series::Scale &scale) override;
};
Ref<BarChart> bar_chart(lv_obj_t *parent, BarChartOptions options);

struct LevelMeterOptions {
    std::string label{};
    float value = 0;
    Maybe peak{};                                       // The highest of late, as the app says: the meter remembers nothing. Left out: none is drawn, and neither is one that isn't above the value
    float min = 0, max = 100, step = 1;
    std::string unit{};
    std::vector<Band> bands{};                          // Its colour, by where the value is
    Tone tone = Tone::Primary;                          // Where there are none
    int width = FILL;
};

// How much there is right now, and how much there was at most: sound, load
class LevelMeter final : public Component {
public:
    LevelMeter(lv_obj_t *parent, LevelMeterOptions options);
    void set(float value, Maybe peak = {});
    float value() const { return _options.value; }
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    Tone tone_at(float value) const;
    bool has_peak() const { return _options.peak && *_options.peak > _options.value; }
    LevelMeterOptions _options;
    Tween _at;
};
Ref<LevelMeter> level_meter(lv_obj_t *parent, LevelMeterOptions options);

struct RangeBarOptions {
    std::string label{};
    float value = 0, low = 25, high = 75;               // Between these two it is as it should be
    float min = 0, max = 100, step = 1;
    std::string unit{};
    Tone tone = Tone::Success;                          // Between them
    Tone outside = Tone::Warning;
    int width = FILL;
};

// Where a value lies: within what is usual, or beside it
class RangeBar final : public Component {
public:
    RangeBar(lv_obj_t *parent, RangeBarOptions options);
    void set(float value);
    float value() const { return _options.value; }
    bool is_inside() const { return _options.value >= _options.low && _options.value <= _options.high; }
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    RangeBarOptions _options;
    Tween _at;
};
Ref<RangeBar> range_bar(lv_obj_t *parent, RangeBarOptions options);

} // namespace arx
