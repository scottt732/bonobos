#include "../charts.hpp"
#include "../controls.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// A label, and across from it a value
static void paint_head(Painter &p, const std::string &label, const std::string &value, int width, uint32_t behind, uint32_t ink, int pad = 0)
{
    const Theme &t = p.theme;
    const Face &face = t.body();
    const int high = sizes::HEAD.of(t), words = LV_MIN(text_width(face, value) + 1, width * 7 / 10);
    p.text(face, value, {width - pad - words, 0, words, high}, Align::Right, ink);
    p.text(face, label, {pad, 0, width - 2 * pad - words - t.metrics.gap, high}, Align::Left, readable(t.colors().background.on, behind));
}

// --- Chart --------------------------------------------------------------------------------------------------------

Chart::Chart(lv_obj_t *parent, std::string id, std::string label, std::vector<Point> points, int point, int width, About about, std::function<void(int)> on_change)
    : Component(parent, std::move(id), std::move(label)), _about(std::move(about)), _points(std::move(points)), _on_change(std::move(on_change))
{
    give_ids(_points);
    const int last = static_cast<int>(_points.size()) - 1;
    _moved = point >= 0 && point < last;
    _at = _moved ? point : last;
    set_width(width);
    set_touchable(true);
}

void Chart::set_points(std::vector<Point> points)
{
    fit_points(points);
    give_ids(points);
    const std::vector<Point> before = std::exchange(_points, std::move(points));
    const int last = static_cast<int>(_points.size()) - 1, same = same_in(_points, before, _at);
    const bool gone = _moved && same < 0 && last >= 0;
    _at = !_moved ? last : same >= 0 ? same : LV_MIN(_at, last);
    _moved = _moved && _at < last;
    resize();
    changed();
    if (gone) {
        stage()->renew(*this);
    }
}

void Chart::show(int point)
{
    if (waits(0, [this, point] { show(point); })) {
        return;
    }
    place(point);
}

void Chart::place(int point)
{
    const int last = static_cast<int>(_points.size()) - 1;
    point = point >= 0 && point <= last ? point : last;     // As one that is made so: beyond is the last
    _moved = point < last;
    if (point != _at) {
        _at = point;
        invalidate();
        changed();
    }
}

void Chart::go(int point)
{
    if (point != _at) {
        place(point);
        outdated();
        call(_on_change, point);
    }
}

void Chart::turned(int steps)
{
    const int count = static_cast<int>(_points.size());
    if (count) {
        go(LV_CLAMP(0, _at + LV_CLAMP(-count, steps, count), count - 1));
    }
}

void Chart::fit_points(std::vector<Point> &points) const
{
    for (const ChartSeries &one : _series) {
        points.resize(LV_MAX(points.size(), one.values.size()));
    }
}

std::vector<float> Chart::values(int line) const
{
    const std::vector<float> *own = _series.empty() ? nullptr : &_series[static_cast<size_t>(line)].values;
    std::vector<float> all;
    all.reserve(_points.size());
    for (size_t i = 0; i < _points.size(); i++) {
        all.push_back(!own ? _points[i].value : i < own->size() ? (*own)[i] : NAN);
    }
    return all;
}

std::string Chart::name_of(int line) const
{
    const std::string &name = _series[static_cast<size_t>(line)].label;
    return name.empty() ? word("line_n", {{"n", std::to_string(line + 1)}}) : name;
}

std::string Chart::text(int line, float value, bool read) const
{
    const ChartSeries *own = _series.empty() ? nullptr : &_series[static_cast<size_t>(line)];
    return read && !std::isfinite(value) ? word("not_known") : number_text(value, own && own->step > 0 ? own->step : _about.step, own && !own->unit.empty() ? own->unit : _about.unit);
}

std::string Chart::reads() const
{
    std::string says;
    if (_series.empty()) {
        says = said_of(values(0), _about.step, _about.unit);
    }
    std::vector<std::string> each;
    for (size_t i = 0; i < _series.size(); i++) {
        const ChartSeries &one = _series[i];
        each.push_back(word("label_and_value", {{"label", name_of(static_cast<int>(i))}, {"value", said_of(values(static_cast<int>(i)), one.step > 0 ? one.step : _about.step, one.unit.empty() ? _about.unit : one.unit)}}));
    }
    says = each.empty() ? says : sentences(each);
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

std::string Chart::words_of(int point, bool read) const
{
    const Point &one = _points[static_cast<size_t>(point)];
    std::vector<std::string> each;
    for (int line = 0; line < lines(); line++) {
        const std::string value = text(line, values(line)[static_cast<size_t>(point)], read);
        each.push_back(_series.empty() ? value : word("name_and_value", {{"name", name_of(line)}, {"value", value}}));
    }
    return word("label_and_value", {{"label", one.label.empty() ? word("point_n", {{"n", std::to_string(point + 1)}}) : one.label}, {"value", joined(each)}});
}

void Chart::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    one.label = reads();
    const int count = static_cast<int>(_points.size()), from = LV_MAX(0, _at - 50);
    for (int i = from; i < LV_MIN(count, from + 101); i++) {
        one.items.push_back({_points[static_cast<size_t>(i)].id, words_of(i, true), false});
    }
    one.items_start = from;
    one.total = count;
    one.focused = _at;
    to.push_back(std::move(one));
}

Result Chart::perform(const std::string &, const Operation &operation)
{
    const int count = static_cast<int>(_points.size());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = count ? moved_by(_at, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        go(to);
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (count == 0) {
        return Result::NoEffect;
    }
    for (int i = 0; i < count && !operation.option.empty(); i++) {
        if (_points[static_cast<size_t>(i)].id == operation.option) {
            go(i);
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;     // It is on that already
}

// The mark around it has round corners
static int chart_pad(const Theme &theme)
{
    return theme.metrics.tiny ? 0 : theme.px(8);
}

int Chart::head() const
{
    return sizes::HEAD.of(theme());
}

Extent Chart::measure(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const bool named = std::any_of(_points.begin(), _points.end(), [](const Point &one) { return !one.label.empty(); });
    const int picture = _about.height ? _about.height : sizes::CHART.of(t);
    return {width == NATURAL ? t.metrics.column() : width, head() + picture + (named && !tiny ? t.fonts.small.cap + t.px(20) : 0) + legend()};
}

static int legend_row(const Theme &theme)
{
    return theme.fonts.small.cap + (theme.metrics.tiny ? 3 : theme.px(16));
}

int Chart::legend() const
{
    return _series.empty() ? 0 : static_cast<int>(_series.size()) * legend_row(theme()) + (theme().metrics.tiny ? 3 : theme().px(12));
}

series::Scale Chart::scale(int line) const
{
    if (_about.max > _about.min) {
        return {_about.min, _about.max, (_about.max - _about.min) / 2};
    }
    std::vector<float> all;
    float least = 0;
    for (int i = apart() ? line : 0; i < (apart() ? line + 1 : lines()); i++) {
        const std::vector<float> own = values(i);
        all.insert(all.end(), own.begin(), own.end());
        const Maybe &step = _series.empty() || !_series[static_cast<size_t>(i)].least_step ? _least_step : _series[static_cast<size_t>(i)].least_step;
        least = LV_MAX(least, step.value_or(0));
    }
    if (series::summary_of(all).count) {                // Of several on one scale the largest step counts
        const series::Span span = series::span_of(all, least);
        all.push_back(span.low), all.push_back(span.high);
    }
    return series::scale_of(all, _about.bars, 3);
}

// Without the numbers at its left and the words below
Box Chart::plot(const series::Scale &scale) const
{
    const Theme &t = theme();
    if (t.metrics.tiny) {
        return {1, head(), bounds().w - 2, bounds().h - head() - legend()};
    }
    const Face &small = t.fonts.small;
    const int wide = apart() ? chart_pad(t) : LV_MAX(text_width(small, number_text(scale.low, scale.step)), text_width(small, number_text(scale.high, scale.step))) + t.px(12) + chart_pad(t);
    const int above = small.cap / 2 + t.px(2), picture = _about.height ? _about.height : sizes::CHART.of(t);
    return {wide, head() + above, bounds().w - wide - chart_pad(t), picture - 2 * above};
}

int Chart::x_of(Box box, int point) const
{
    const int count = static_cast<int>(_points.size());
    if (_about.bars) {
        return box.x + box.w * (2 * point + 1) / LV_MAX(2, 2 * count);
    }
    const int inset = theme().metrics.tiny ? 1 : theme().px(8);
    return count < 2 ? box.cx() : box.x + inset + (box.w - 2 * inset) * point / (count - 1);
}

int Chart::y_of(Box box, const series::Scale &scale, float value) const
{
    return box.bottom() - 1 - to_whole(series::share_of(value, scale.low, scale.high) * static_cast<float>(box.h - 1));
}

uint32_t Chart::color() const
{
    return readable(tone_color(theme(), _about.tone), behind(), 3);
}

uint32_t Chart::color(int line) const
{
    if (_series.empty()) {
        return color();
    }
    const std::optional<Tone> &tone = _series[static_cast<size_t>(line)].tone;
    return tone ? readable(tone_color(theme(), *tone), behind(), 3) : share_color(theme(), line % SHARE_COLORS, behind());
}

void Chart::paint_dot(Painter &p, series::Dot dot, int x, int y, int radius, uint32_t color) const
{
    switch (dot) {
    case series::Dot::Disc: p.disc(x, y, radius, color); break;
    case series::Dot::Square: p.rect({x - radius, y - radius, 2 * radius + 1, 2 * radius + 1}, 0, color); break;
    case series::Dot::Triangle: p.triangle(x, y - radius - 1, x + radius + 1, y + radius, x - radius - 1, y + radius, color); break;
    case series::Dot::Ring:
        p.disc(x, y, radius, behind());
        p.circle(x, y, radius, LV_MAX(1, radius / 2), color);
        break;
    }
}

// Straight on through its points, with its line and its gaps in turn
static void paint_stroke(Painter &p, const std::vector<lv_point_t> &way, const series::Stroke &stroke, int width, uint32_t color)
{
    const Theme &t = p.theme;
    float lengths[4];
    for (int i = 0; i < 4; i++) {
        lengths[i] = static_cast<float>(t.metrics.tiny ? stroke.tiny[i] : stroke.lengths[i] ? t.px(static_cast<float>(stroke.lengths[i])) : 0);
    }
    const bool whole = lengths[0] <= 0;
    int part = 0;
    float left = lengths[0];
    for (size_t i = 1; i < way.size(); i++) {
        const float dx = static_cast<float>(way[i].x - way[i - 1].x), dy = static_cast<float>(way[i].y - way[i - 1].y), all = sqrtf(dx * dx + dy * dy);
        if (whole) {
            p.line(way[i - 1].x, way[i - 1].y, way[i].x, way[i].y, width, color);
            continue;
        }
        const auto at = [&](float gone) { return lv_point_t{way[i - 1].x + to_whole(dx * gone / all), way[i - 1].y + to_whole(dy * gone / all)}; };
        for (float gone = 0; gone < all;) {
            const float to = LV_MIN(all, gone + left);
            if (part % 2 == 0) {
                const lv_point_t from = at(gone), end = at(to);
                p.line(from.x, from.y, end.x, end.y, width, color, false);
            }
            left -= to - gone;
            gone = to;
            if (left <= 0.001f) {
                part = (part + 1) % 4;
                left = lengths[part];
            }
        }
    }
}

// What each line is, how it is drawn, and its value at the point that the chart is on
void Chart::paint_legend(Painter &p) const
{
    const Theme &t = theme();
    const Face &small = t.fonts.small;
    const bool tiny = t.metrics.tiny;
    const int row = legend_row(t), pad = chart_pad(t), sample = tiny ? 13 : t.px(56), gap = tiny ? 3 : t.px(12);
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    int top = bounds().h - static_cast<int>(_series.size()) * row;
    for (int line = 0; line < static_cast<int>(_series.size()); line++, top += row) {
        const series::Stroke &stroke = series::STROKES_OF[line % series::STROKES];
        const int y = top + row / 2;
        paint_stroke(p, {{pad, y}, {pad + sample, y}}, stroke, tiny ? 1 : t.px(4), color(line));
        paint_dot(p, stroke.dot, pad + sample / 2, y, tiny ? 1 : t.px(6), color(line));
        const std::string value = point() < 0 ? std::string() : text(line, values(line)[static_cast<size_t>(point())], false);
        const int wide = LV_MIN(text_width(small, value) + 1, bounds().w / 2), left = pad + sample + gap;
        p.text(small, value, {bounds().w - pad - wide, top, wide, row}, Align::Right, ink);
        p.text(small, name_of(line), {left, top, bounds().w - pad - wide - gap - left, row}, Align::Left, muted);
    }
}

void Chart::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const uint32_t muted = readable(t.colors().muted, behind()), text = readable(t.colors().background.on, behind());
    std::string value;
    if (_at >= 0) {
        const std::string &name = _points[static_cast<size_t>(_at)].label;
        value = !_series.empty() ? name.empty() ? word("point_n", {{"n", std::to_string(_at + 1)}}) : name : name.empty() || tiny ? this->text(0, _points[static_cast<size_t>(_at)].value, false) : words_of(_at, false);
    }
    paint_head(p, label(), _at < 0 ? word("no_points") : value, bounds().w, behind(), _at < 0 ? muted : held() ? readable(t.colors().primary.color, behind()) : text, chart_pad(t));
    paint_legend(p);
    if (_points.empty()) {
        return;
    }
    const series::Scale scale = this->scale(0);
    const Box box = plot(scale);
    if (!tiny) {
        const int lines = scale.step > 0 ? LV_MIN(10, to_whole((scale.high - scale.low) / scale.step)) : 0;
        for (int i = 0; i <= lines; i++) {
            const float at = scale.low + scale.step * static_cast<float>(i);
            const int y = y_of(box, scale, at);
            if (apart()) {                          // Only where all of them end
                if (i == 0 || i == lines) {
                    p.rect({box.x, y, box.w, 1}, 0, dividing_line(t, behind()));
                }
                continue;
            }
            p.rect({box.x, y, box.w, 1}, 0, dividing_line(t, behind()));
            p.text(t.fonts.small, number_text(at, scale.step), {0, y - t.fonts.small.cap / 2, box.x - t.px(10), t.fonts.small.cap}, Align::Right, muted);
        }
        // The first and the last, and the one that it is on if there is room for it between them
        const int count = static_cast<int>(_points.size()), below = bounds().h - legend() - t.fonts.small.cap - t.px(6);
        std::vector<Box> taken;
        for (const int i : {_at, 0, count - 1}) {
            const std::string &words = _points[static_cast<size_t>(i)].label;
            const int wide = text_width(t.fonts.small, words) + 1;
            const Box place = {LV_CLAMP(chart_pad(t), x_of(box, i) - wide / 2, LV_MAX(chart_pad(t), bounds().w - chart_pad(t) - wide)), below, wide, t.fonts.small.cap};
            if (std::none_of(taken.begin(), taken.end(), [&](const Box &one) { return place.x < one.right() + t.px(10) && one.x < place.right() + t.px(10); })) {
                p.text(t.fonts.small, words, place, Align::Center, i == _at ? text : muted);
                taken.push_back(place);
            }
        }
    }
    paint_points(p, box, scale);
}

bool Chart::touch(const Touch &touch)
{
    if (touch.phase == Touch::Drag && !_points.empty() && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        finger_has();
        tapped(touch.x, touch.y);
        return true;
    }
    return false;
}

void Chart::tapped(int x, int)
{
    if (!enabled() || _points.empty()) {
        return;
    }
    if (!take_dial(0, true) || _points.empty()) {
        return;
    }
    const Box box = plot(scale(0));
    const int count = static_cast<int>(_points.size()), first = x_of(box, 0), last = x_of(box, count - 1);
    go(series::nearest(static_cast<float>(x - first) / static_cast<float>(LV_MAX(1, last - first)), count));
}

// --- LineChart ----------------------------------------------------------------------------------------------------

LineChart::LineChart(lv_obj_t *parent, LineChartOptions options)
    : Chart(parent, options.id, options.label, {}, -1, options.width, {options.min, options.max, options.step, options.unit, options.tone, options.height, false}, std::move(options.on_change)), _filled(options.filled)
{
    _series = std::move(options.series), _own_scales = options.own_scales, _least_step = options.least_step;
    set_points(std::move(options.points));
    show(options.point);
}

void LineChart::set_series(std::vector<ChartSeries> series, std::vector<Point> points)
{
    _series = std::move(series);
    set_points(std::move(points));
}

// From one hole to the next, and never through one. What stands alone between two is a dot
void LineChart::paint_line(Painter &p, int line, Box box, const series::Scale &scale) const
{
    const Theme &t = theme();
    const int width = t.metrics.tiny ? 1 : t.px(4);
    const std::vector<float> all = values(line);
    const series::Stroke &stroke = series::STROKES_OF[line % series::STROKES];
    for (const series::Piece &piece : series::pieces_of(all)) {
        std::vector<lv_point_t> way;
        for (int i = piece.from; i <= piece.to; i++) {
            way.push_back({x_of(box, i), y_of(box, scale, all[static_cast<size_t>(i)])});
        }
        way.size() > 1 ? paint_stroke(p, way, stroke, width, color(line)) : paint_dot(p, stroke.dot, way[0].x, way[0].y, LV_MAX(1, width * 3 / 4), color(line));
    }
}

void LineChart::paint_points(Painter &p, Box box, const series::Scale &scale)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    if (_filled && _series.empty() && !t.skin.one_bit()) {
        const uint32_t area = area_color(t, _about.tone, behind());
        const std::vector<float> all = values(0);
        for (const series::Piece &piece : series::pieces_of(all)) {
            for (int i = piece.from + 1; i <= piece.to; i++) {
                const int from = x_of(box, i - 1), to = x_of(box, i), a = y_of(box, scale, all[static_cast<size_t>(i) - 1]), b = y_of(box, scale, all[static_cast<size_t>(i)]);
                for (int x = from; x < to; x++) {
                    const int y = a + (b - a) * (x - from) / LV_MAX(1, to - from);
                    p.rect({x, y, 1, box.bottom() - y}, 0, area);
                }
            }
        }
    }
    for (int line = 0; line < lines(); line++) {
        paint_line(p, line, box, apart() ? this->scale(line) : scale);
    }
    const int at = point(), x = x_of(box, at), dot = tiny ? 1 : t.px(8);
    if (held() || !tiny) {
        p.rect({x - (tiny ? 0 : t.px(1)), box.y, tiny ? 1 : LV_MAX(1, t.px(2)), box.h}, 0, held() ? t.colors().focus : dividing_line(t, behind()));
    }
    for (int line = 0; line < lines(); line++) {
        if (const float value = values(line)[static_cast<size_t>(at)]; std::isfinite(value)) {
            const int y = y_of(box, apart() ? this->scale(line) : scale, value);
            const series::Dot what = series::STROKES_OF[line % series::STROKES].dot;
            p.disc(x, y, dot + (tiny ? 0 : t.px(3)), behind());
            paint_dot(p, what, x, y, dot, color(line));
        }
    }
}

Ref<LineChart> line_chart(lv_obj_t *parent, LineChartOptions options)
{
    return make_with<LineChart>(parent, std::move(options));
}

// --- BarChart -----------------------------------------------------------------------------------------------------

BarChart::BarChart(lv_obj_t *parent, BarChartOptions options)
    : Chart(parent, options.id, options.label, std::move(options.points), options.point, options.width, {options.min, options.max, options.step, options.unit, options.tone, options.height, true}, std::move(options.on_change))
{
}

void BarChart::paint_points(Painter &p, Box box, const series::Scale &scale)
{
    const Theme &t = theme();
    const std::vector<Point> &all = points();
    const int count = static_cast<int>(all.size()), gap = LV_MAX(count > box.w / 2 ? 0 : 1, box.w / count / 4), zero = y_of(box, scale, 0);
    for (int i = 0; i < count; i++) {
        const float value = all[static_cast<size_t>(i)].value;
        if (!std::isfinite(value)) {
            continue;
        }
        const int left = box.x + box.w * i / count + gap / 2, right = box.x + box.w * (i + 1) / count - (gap + 1) / 2, y = y_of(box, scale, value);
        const Box bar = {left, LV_MIN(y, zero), LV_MAX(1, right - left), LV_MAX(LV_ABS(zero - y), t.metrics.tiny ? 1 : t.px(2))};
        if (t.skin.one_bit() && i != point() && bar.w > 2 && bar.h > 2) {
            p.frame(bar, 0, color(), 1);
        } else {
            p.rect(bar, LV_MIN(t.control_radius(bar.w), t.px(6)), i == point() ? color() : past_bar(t, _about.tone, behind()));
        }
    }
}

Ref<BarChart> bar_chart(lv_obj_t *parent, BarChartOptions options)
{
    return make_with<BarChart>(parent, std::move(options));
}

// --- LevelMeter ---------------------------------------------------------------------------------------------------

LevelMeter::LevelMeter(lv_obj_t *parent, LevelMeterOptions options)
    : Component(parent, {}, options.label), _options(std::move(options)), _at(*this, series::share_of(_options.value, _options.min, _options.max))
{
    set_width(_options.width);
}

void LevelMeter::set(float value, Maybe peak)
{
    _options.value = value;
    _options.peak = peak;
    _at.go(series::share_of(value, _options.min, _options.max), theme().quick());
    invalidate();
}

std::string LevelMeter::reads() const
{
    const std::string now = number_text(_options.value, _options.step, _options.unit);
    return joined({label().empty() ? now : word("label_and_value", {{"label", label()}, {"value", now}}), has_peak() ? word("peak", {{"peak", number_text(*_options.peak, _options.step, _options.unit)}}) : std::string()});
}

Tone LevelMeter::tone_at(float value) const
{
    for (const Band &band : _options.bands) {
        if (value <= band.to) {
            return band.tone;
        }
    }
    return _options.bands.empty() ? _options.tone : _options.bands.back().tone;
}

Extent LevelMeter::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, sizes::HEAD.of(t) + (t.metrics.tiny ? 9 : t.px(30))};
}

void LevelMeter::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int top = sizes::HEAD.of(t), high = sizes::METER.of(t);
    paint_head(p, label(), number_text(_options.value, _options.step, _options.unit), bounds().w, behind(), readable(t.colors().background.on, behind()));
    const Box box = {0, top + (bounds().h - top - high) / 2, bounds().w, high};
    p.track(box, 0, _at.now(), t.skin.one_bit() ? 0xFFFFFF : readable(tone_color(t, tone_at(_options.value)), behind(), 3));
    if (has_peak()) {
        const int wide = tiny ? 1 : t.px(4), more = tiny ? 1 : t.px(5);
        const int x = LV_CLAMP(0, to_whole(series::share_of(*_options.peak, _options.min, _options.max) * static_cast<float>(box.w)) - wide, box.w - wide);
        p.rect({x, box.y - more, wide, box.h + 2 * more}, wide / 2, t.skin.one_bit() ? 0xFFFFFF : readable(tone_color(t, tone_at(*_options.peak)), behind(), 3));
    }
}

Ref<LevelMeter> level_meter(lv_obj_t *parent, LevelMeterOptions options)
{
    return make<LevelMeter>(parent, std::move(options));
}

// --- RangeBar -----------------------------------------------------------------------------------------------------

RangeBar::RangeBar(lv_obj_t *parent, RangeBarOptions options)
    : Component(parent, {}, options.label), _options(std::move(options)), _at(*this, series::share_of(_options.value, _options.min, _options.max))
{
    set_width(_options.width);
}

void RangeBar::set(float value)
{
    _options.value = value;
    _at.go(series::share_of(value, _options.min, _options.max), theme().normal());
    invalidate();
}

std::string RangeBar::reads() const
{
    const auto text = [&](float value) { return number_text(value, _options.step, _options.unit); };
    const char *id = is_inside() ? "between" : _options.value < _options.low ? "below" : "above";
    const std::string says = word(id, {{"value", text(_options.value)}, {"low", text(_options.low)}, {"high", text(_options.high)}});
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

Extent RangeBar::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, sizes::HEAD.of(t) + (t.metrics.tiny ? 9 : t.px(34) + t.fonts.small.cap)};
}

void RangeBar::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int top = sizes::HEAD.of(t), high = sizes::RANGE_TRACK.of(t), thumb = sizes::RANGE_THUMB.of(t), middle = top + (tiny ? 5 : thumb / 2 + t.px(1));
    const uint32_t color = bit ? 0xFFFFFF : readable(tone_color(t, is_inside() ? _options.tone : _options.outside), behind());
    paint_head(p, label(), number_text(_options.value, _options.step, _options.unit), bounds().w, behind(), is_inside() ? readable(colors.background.on, behind()) : color);
    const Box box = {thumb / 2, middle - high / 2, bounds().w - thumb, high};
    const auto x = [&](float share) { return box.x + to_whole(share * static_cast<float>(box.w)); };
    const int radius = t.control_radius(high), low = x(series::share_of(_options.low, _options.min, _options.max)), end = x(series::share_of(_options.high, _options.min, _options.max));
    if (bit) {
        p.rect({box.x, middle, box.w, 1}, 0, 0xFFFFFF);
    } else {
        p.rect(box, radius, t.skin.track == Track::Thin ? colors.outline : colors.raised.color);
    }
    p.rect({low, box.y, LV_MAX(1, end - low), high}, radius, bit ? 0xFFFFFF : readable(tone_color(t, _options.tone), behind(), 3));
    const int at = x(_at.now()), half = thumb / 2;
    p.disc(at, middle, half, bit ? 0 : behind());
    p.disc(at, middle, half - (tiny ? 1 : t.px(4)), color);
    if (bit) {
        p.circle(at, middle, half, 1, 0xFFFFFF);
    }
    if (!tiny) {                                        // The two ends of what is usual, below them
        const Face &small = t.fonts.small;
        const int below = bounds().h - small.cap - 1;
        const std::string from = number_text(_options.low, _options.step), to = number_text(_options.high, _options.step);
        const int a = text_width(small, from) + 1, b = text_width(small, to) + 1, first = LV_CLAMP(0, low - a / 2, bounds().w - a), second = LV_CLAMP(0, end - b / 2, bounds().w - b);
        const uint32_t ink = readable(colors.muted, behind());
        if (second > first + a + t.px(8)) {
            p.text(small, from, {first, below, a, small.cap}, Align::Left, ink);
            p.text(small, to, {second, below, b, small.cap}, Align::Left, ink);
        } else {                                        // They are too near to each other
            const std::string both = word("low_to_high", {{"low", from}, {"high", to}});
            const int wide = text_width(small, both) + 1;
            p.text(small, both, {LV_CLAMP(0, (low + end - wide) / 2, bounds().w - wide), below, wide, small.cap}, Align::Left, ink);
        }
    }
}

Ref<RangeBar> range_bar(lv_obj_t *parent, RangeBarOptions options)
{
    return make<RangeBar>(parent, std::move(options));
}

} // namespace arx
