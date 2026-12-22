#include "../values.hpp"

#include <algorithm>
#include <cmath>

namespace kit {

// The arcs of dials and gauges leave a gap at the bottom
static constexpr float ARC_START = 225, ARC_SWEEP = 270;

// --- Ranged -------------------------------------------------------------------------------------------------------

Ranged::Ranged(lv_obj_t *parent, std::string id, std::string label, float value, float min, float max, float step, std::string unit,
               std::function<void(float)> on_change)
    : Component(parent, std::move(id), std::move(label)), _on_change(std::move(on_change)), _value(LV_CLAMP(min, value, max)), _min(min), _max(max),
      _step(step > 0 ? step : 1), _unit(std::move(unit)), _shown(*this, _value)
{
    set_touchable(true);
}

float Ranged::fit(float value) const
{
    const float stepped = _min + roundf((value - _min) / _step) * _step;
    return LV_CLAMP(_min, stepped, _max);
}

std::string Ranged::widest() const
{
    const std::string low = words(_min), high = words(_max);
    return low.size() > high.size() ? low : high;
}

void Ranged::set_value(float value)
{
    value = LV_CLAMP(_min, value, _max);
    if (value != _value) {
        _value = value;
        _shown.go(value, theme().normal());
        changed();
    }
}

void Ranged::set_range(float min, float max, float step)
{
    _min = min;
    _max = max;
    _step = step > 0 ? step : 1;
    _value = LV_CLAMP(min, _value, max);
    _shown.jump(_value);
    resize();
    changed();
}

void Ranged::put(float value, bool glide)
{
    value = fit(value);
    if (value == _value) {
        return;
    }
    _value = value;
    _shown.go(value, glide ? theme().quick() : 0);
    changed();
    call(_on_change, value);
}

void Ranged::nudge(int steps)
{
    put(_value + static_cast<float>(steps) * _step, true);
}

void Ranged::turned(int steps)
{
    // A long scale takes many turns, so turning fast goes further
    const uint32_t gap = lv_tick_elaps(_turned);
    const bool up = steps > 0, same = up == _up;
    _turned = lv_tick_get();
    _up = up;
    const float count = (_max - _min) / _step;
    const int faster = !same || count <= 40 ? 1 : gap < 30 ? (count > 200 ? 8 : 4) : gap < 70 ? 2 : 1;
    nudge(steps * faster);
}

void Ranged::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Range);
    one.value = _value;
    one.min = _min;
    one.max = _max;
    one.step = _step;
    one.unit = _unit;
    to.push_back(std::move(one));
}

Result Ranged::perform(const std::string &, const Operation &operation)
{
    const float before = _value;
    if (operation.op == Op::Set) {
        if (!std::isfinite(operation.value)) {
            return Result::BadArguments;
        }
        if (fit(operation.value) == before) {
            return Result::Done;
        }
        put(operation.value, true);
        return Result::Done;
    }
    if (operation.op == Op::Nudge) {
        if (fit(before + static_cast<float>(operation.delta) * _step) == before) {
            return Result::NoEffect;
        }
        nudge(operation.delta);
        return Result::Done;
    }
    return Result::Unsupported;
}

// --- Slider -------------------------------------------------------------------------------------------------------

static int side_of(const Theme &theme)
{
    return theme.metrics.tiny ? theme.metrics.thumb / 2 : LV_MAX(theme.metrics.thumb, theme.track_width()) / 2;
}

static int head_height(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.small.cap + 4 : theme.px(42);
}

static Box slider_track(const Theme &theme, const Box &bounds, bool bare, int left)
{
    const int side = side_of(theme), high = theme.track_width();
    const int top = bare ? 0 : head_height(theme);
    return {left + side, top + (bounds.h - top - high) / 2, bounds.w - left - 2 * side, high};
}

static Extent slider_extent(const Theme &theme, int width, bool bare)
{
    if (width == NATURAL) {
        width = theme.metrics.column();
    }
    return {width, (bare ? 0 : head_height(theme)) + (theme.metrics.tiny ? theme.metrics.thumb + 2 : LV_MAX(theme.metrics.thumb, theme.track_width()) + theme.px(12))};
}

static void slider_head(Painter &p, const std::string &label, const std::string &value, int width, bool strong, int pad)
{
    const Theme &theme = p.theme;
    const Face &face = theme.metrics.tiny ? theme.fonts.small : theme.fonts.text;
    const Box head = {0, 0, width, head_height(theme)};
    const int words = text_width(face, value);
    p.text(face, value, head.inset(pad, 0), Align::Right, strong ? readable(theme.colors().primary.color, theme.colors().background.color) : theme.colors().background.on);
    p.text(face, label, {pad, 0, width - words - 2 * pad - theme.metrics.gap, head.h}, Align::Left, theme.colors().background.on);
}

Slider::Slider(lv_obj_t *parent, SliderOptions options)
    : Ranged(parent, options.id.empty() ? make_id(options.label) : options.id, options.label, options.value, options.min, options.max, options.step,
             options.unit, std::move(options.on_change)),
      _icon(options.icon), _bare(options.label.empty())
{
    set_width(options.width);
}

Extent Slider::measure(int width)
{
    return slider_extent(theme(), width, _bare);
}

int Slider::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

Box Slider::track() const
{
    return slider_track(theme(), bounds(), _bare, _icon ? theme().icon(Size::Medium) + theme().metrics.gap / 2 : 0);
}

void Slider::paint(Painter &p)
{
    if (!_bare) {
        slider_head(p, label(), words(value()), bounds().w, held(), theme().metrics.tiny ? 0 : side_of(theme()));
    }
    const Box box = track();
    if (_icon) {
        p.icon(*_icon, theme().icon(Size::Medium) / 2, box.cy(), theme().icon(Size::Medium), readable(theme().colors().muted, behind(), 3));
    }
    const float at = part(shown());
    const uint32_t color = theme().colors().primary.color;
    // On a symmetric scale the fill starts in the middle
    const float zero = min() < 0 && max() > 0 ? part(0) : 0;
    p.track(box, LV_MIN(zero, at), LV_MAX(zero, at), color);
    p.thumb(box.x + static_cast<int>(lroundf(LV_CLAMP(0.0f, at, 1.0f) * box.w)), box.cy(), theme().metrics.thumb, color);
}

bool Slider::touch(const Touch &touch)
{
    if (touch.phase == Touch::Drag && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        stage()->focus(this, 0, true);
        const Box box = track();
        put(min() + (max() - min()) * static_cast<float>(touch.x - box.x) / LV_MAX(1, box.w), false);
        return true;
    }
    return false;
}

void Slider::tapped(int x, int y)
{
    const Box box = track();
    Ranged::tapped(x, y);
    if (enabled() && y >= box.y - theme().metrics.thumb && x >= box.x - side_of(theme())) {
        put(min() + (max() - min()) * static_cast<float>(x - box.x) / LV_MAX(1, box.w), true);
    }
}

Ref<Slider> slider(lv_obj_t *parent, SliderOptions options)
{
    return make<Slider>(parent, std::move(options));
}

// --- RangeSlider --------------------------------------------------------------------------------------------------

RangeSlider::RangeSlider(lv_obj_t *parent, RangeSliderOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    set_width(_options.width);
    set_touchable(true);
}

Extent RangeSlider::measure(int width)
{
    return slider_extent(theme(), width, _options.label.empty());
}

int RangeSlider::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

Box RangeSlider::track() const
{
    return slider_track(theme(), bounds(), _options.label.empty(), 0);
}

void RangeSlider::set(float low, float high)
{
    _options.low = LV_CLAMP(_options.min, low, _options.max);
    _options.high = LV_CLAMP(_options.low, high, _options.max);
    invalidate();
    changed();
}

void RangeSlider::put(bool second, float value)
{
    value = _options.min + roundf((value - _options.min) / _options.step) * _options.step;
    float &mine = second ? _options.high : _options.low;
    value = second ? LV_CLAMP(_options.low, value, _options.max) : LV_CLAMP(_options.min, value, _options.high);
    if (value != mine) {
        mine = value;
        invalidate();
        changed();
        call(_options.on_change, _options.low, _options.high);
    }
}

void RangeSlider::turned(int steps)
{
    put(_second, (_second ? _options.high : _options.low) + static_cast<float>(steps) * _options.step);
}

bool RangeSlider::next_part()
{
    _second = !_second;
    return _second;         // The second press is for the second number, the third lets go
}

bool RangeSlider::touch(const Touch &touch)
{
    const Box box = track();
    const float span = _options.max - _options.min;
    const float there = _options.min + span * static_cast<float>(touch.x - box.x) / LV_MAX(1, box.w);
    if (touch.phase == Touch::Drag && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        if (!held()) {
            stage()->focus(this, 0, true);
            const float from = there - span * static_cast<float>(touch.dx) / LV_MAX(1, box.w);
            _second = fabsf(from - _options.high) < fabsf(from - _options.low) || (from > _options.high);
        }
        put(_second, there);
        return true;
    }
    if (touch.phase == Touch::Down && held()) {
        _second = fabsf(there - _options.high) < fabsf(there - _options.low);
        invalidate();
    }
    return false;
}

void RangeSlider::paint(Painter &p)
{
    if (!_options.label.empty()) {
        slider_head(p, label(), number_text(_options.low, _options.step) + " - " + number_text(_options.high, _options.step, _options.unit), bounds().w, held(), theme().metrics.tiny ? 0 : side_of(theme()));
    }
    const Box box = track();
    const float span = LV_MAX(_options.max - _options.min, 0.0001f);
    const float low = (_options.low - _options.min) / span, high = (_options.high - _options.min) / span;
    const uint32_t color = theme().colors().primary.color;
    p.track(box, low, high, color);
    for (const bool second : {false, true}) {
        const int x = box.x + static_cast<int>(lroundf((second ? high : low) * box.w));
        const int size = theme().metrics.thumb;
        if (held() && second == _second) {
            p.circle(x, box.cy(), size / 2 + theme().px(5), theme().px(3), theme().colors().focus);     // Which of the two the dial moves
        }
        p.thumb(x, box.cy(), size, color);
    }
}

void RangeSlider::describe(std::vector<Affordance> &to) const
{
    for (const bool second : {false, true}) {
        Affordance one = about(Kind::Range);
        one.id += second ? "-high" : "-low";
        one.label += second ? " to" : " from";
        one.value = second ? _options.high : _options.low;
        one.min = second ? _options.low : _options.min;
        one.max = second ? _options.max : _options.high;
        one.step = _options.step;
        one.unit = _options.unit;
        to.push_back(std::move(one));
    }
}

Result RangeSlider::perform(const std::string &which, const Operation &operation)
{
    const bool second = which == id() + "-high";
    if (operation.op == Op::Set) {
        put(second, operation.value);
    } else if (operation.op == Op::Nudge) {
        put(second, (second ? _options.high : _options.low) + static_cast<float>(operation.delta) * _options.step);
    } else {
        return Result::Unsupported;
    }
    return Result::Done;
}

Ref<RangeSlider> range_slider(lv_obj_t *parent, RangeSliderOptions options)
{
    return make<RangeSlider>(parent, std::move(options));
}

// --- Dial ---------------------------------------------------------------------------------------------------------

Dial::Dial(lv_obj_t *parent, DialOptions options)
    : Ranged(parent, options.id, options.label, options.value, options.min, options.max, options.step, options.unit, options.on_change),
      _options(std::move(options)), _drawn(value())
{
}

static int arc_width(const Theme &theme, int size)
{
    if (theme.metrics.tiny) {
        return 5;
    }
    const int width = theme.track_width() * 3 / 2;
    return LV_MIN(size / 8, theme.skin.track == Track::Thin ? theme.px(6) : width);
}

Extent Dial::measure(int)
{
    const Metrics &m = theme().metrics;
    const int size = _options.size ? _options.size : LV_MIN(m.width, m.height) - (m.tiny ? 4 : 2 * theme().px(38));
    return {size, size};
}

void Dial::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int size = bounds().w, thumb = t.metrics.thumb, width = arc_width(t, size);
    const int spare = t.metrics.tiny ? 0 : LV_MAX(0, (thumb - width) / 2);
    const int cx = size / 2, cy = size / 2, radius = size / 2 - spare - 1;
    const uint32_t color = t.tone(_options.tone).color;
    const float at = part(shown());
    const float zero = min() < 0 && max() > 0 ? part(0) : 0;
    p.arc_track(cx, cy, radius, width, ARC_START, ARC_SWEEP, LV_MIN(zero, at), LV_MAX(zero, at), color);
    if (!t.metrics.tiny) {
        const float angle = ARC_START + ARC_SWEEP * LV_CLAMP(0.0f, at, 1.0f), middle = static_cast<float>(radius) - static_cast<float>(width) / 2;
        const int x = circle_x(cx, middle, angle), y = circle_y(cy, middle, angle);
        if (t.skin.thumb == Thumb::Bar || t.skin.thumb == Thumb::Square) {     // A bar across the arc, whatever the angle
            const float half = static_cast<float>(width) / 2 + static_cast<float>(t.px(7));
            const uint32_t ink = t.skin.surface == Surface::Glow ? colors.focus : colors.background.on;
            p.line(circle_x(cx, middle - half, angle), circle_y(cy, middle - half, angle), circle_x(cx, middle + half, angle),
                   circle_y(cy, middle + half, angle), t.px(t.skin.one_bit() ? 18 : 10), ink, false);
        } else {
            p.thumb(x, y, thumb, color);
        }
    }
    // The number, with its label below and its icon above
    const bool large = size >= t.px(230);
    const Face &face = t.metrics.tiny ? t.fonts.title : large ? t.fonts.display : t.fonts.title;
    const int inner = 2 * (radius - width) * 8 / 10;
    p.text(face, words(value()), {cx - inner / 2, cy - face.cap, inner, 2 * face.cap}, Align::Center, colors.background.on);
    if (!label().empty()) {
        const Face &small = large ? t.fonts.text : t.fonts.small;
        const std::string name = t.skin.capitals ? capitals(label()) : label();
        p.text(small, name, {cx - inner / 2, cy + face.cap / 2 + (t.metrics.tiny ? 3 : t.px(18)), inner, small.cap + 2}, Align::Center, readable(colors.muted, behind()));
    }
    if (_options.icon && large) {
        p.icon(*_options.icon, cx, cy - face.cap / 2 - t.px(44), t.icon(Size::Large), readable(color, behind(), 3));
    }
}

void Dial::animated(const Tween &)
{
    // Only the part of the arc that changed and the number are drawn again: a third of the pixels
    const float from = part(_drawn), to = part(shown());
    _drawn = shown();
    const int size = bounds().w;
    if (size <= 0 || theme().skin.states.focus == FocusMark::Glow) {
        invalidate();
        return;
    }
    const int inner = size * 6 / 10;
    invalidate(Box{(size - inner) / 2, size * 3 / 10, inner, size * 45 / 100});
    const float a = ARC_START + ARC_SWEEP * LV_MIN(from, to), b = ARC_START + ARC_SWEEP * LV_MAX(from, to);
    const int reach = theme().metrics.thumb;
    int left = size, top = size, right = 0, bottom = 0;
    for (float angle = a;; angle += 15) {
        const float now = LV_MIN(angle, b);
        const int x = circle_x(size / 2, static_cast<float>(size) / 2 - static_cast<float>(reach) / 2, now), y = circle_y(size / 2, static_cast<float>(size) / 2 - static_cast<float>(reach) / 2, now);
        left = LV_MIN(left, x), right = LV_MAX(right, x), top = LV_MIN(top, y), bottom = LV_MAX(bottom, y);
        if (angle >= b) {
            break;
        }
    }
    invalidate(Box{left - reach, top - reach, right - left + 2 * reach, bottom - top + 2 * reach});
}

float Dial::at(int x, int y) const
{
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    const float away = sqrtf(dx * dx + dy * dy);
    if (away < middle * 0.68f || away > middle * 1.12f) {
        return NAN;
    }
    float angle = atan2f(dx, -dy) * 180 / 3.14159265f - ARC_START;     // From the start of the arc
    while (angle < -45) {
        angle += 360;
    }
    return min() + (max() - min()) * LV_CLAMP(0.0f, angle / ARC_SWEEP, 1.0f);
}

bool Dial::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag) {
        return false;
    }
    const float start = at(touch.x - touch.dx, touch.y - touch.dy), now = at(touch.x, touch.y);
    if (std::isnan(start)) {
        return false;           // It started in the middle: that may be a scroll
    }
    stage()->focus(this, 0, true);
    // Not across the gap from one end to the other
    if (!std::isnan(now) && fabsf(part(now) - part(value())) < 0.5f) {
        put(now, false);
    }
    return true;
}

void Dial::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    const float there = at(x, y);
    if (enabled() && !std::isnan(there)) {
        put(there, true);
    }
}

Ref<Dial> dial(lv_obj_t *parent, DialOptions options)
{
    return make<Dial>(parent, std::move(options));
}

// --- Number -------------------------------------------------------------------------------------------------------

Number::Number(lv_obj_t *parent, NumberOptions options)
    : Ranged(parent, options.id, options.label, options.value, options.min, options.max, options.step, options.unit, std::move(options.on_change))
{
    set_width(options.width);
}

Extent Number::measure(int width)
{
    const int high = theme().control(Size::Medium);
    if (width == NATURAL) {
        width = 2 * high + text_width(theme().fonts.title, widest()) + (theme().metrics.tiny ? 6 : theme().px(32));
        if (!label().empty()) {
            width += text_width(theme().fonts.text, label()) + theme().metrics.gap * 2;
        }
        width = LV_MIN(width, theme().metrics.column());
    }
    return {width, high};
}

int Number::stop_radius(int) const
{
    return theme().control_radius(bounds().h);
}

void Number::paint(Painter &p)
{
    const Colors &colors = theme().colors();
    const int high = bounds().h;
    const int middle = text_width(theme().fonts.title, widest()) + (theme().metrics.tiny ? 6 : theme().px(32));
    const Box box = label().empty() ? bounds() : Box{bounds().w - 2 * high - middle, 0, 2 * high + middle, high};
    if (!label().empty()) {
        p.text(theme().fonts.text, label(), {theme().metrics.tiny ? 0 : theme().px(4), 0, box.x - theme().metrics.gap, high}, Align::Left, colors.background.on);
    }
    Look around = control_look(theme(), theme().skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, behind());
    around.deep = false;
    p.box(box, theme().control_radius(high), around);
    const int size = theme().icon(Size::Small);
    for (const bool more : {false, true}) {
        const bool possible = more ? value() < max() : value() > min();
        const uint32_t ink = possible ? readable(theme().skin.one_bit() ? 0xFFFFFF : colors.primary.color, around.filled ? around.fill : behind()) : mix(around.ink, around.filled ? around.fill : behind(), theme().skin.one_bit() ? 100 : 65);
        p.icon(more ? icons::plus : icons::minus, more ? box.right() - high / 2 : box.x + high / 2, box.cy(), size, ink, 1.4f);
    }
    p.text(theme().fonts.title, words(value()), {box.x + high, box.y, box.w - 2 * high, high}, Align::Center, around.ink);
}

void Number::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    if (!enabled()) {
        return;
    }
    if (x >= bounds().w - bounds().h) {
        nudge(1);
    } else if (x >= (label().empty() ? 0 : bounds().w - 2 * bounds().h - text_width(theme().fonts.title, widest()) - theme().px(32)) && x < bounds().w - bounds().h - text_width(theme().fonts.title, widest())) {
        nudge(-1);
    }
}

Ref<Number> number(lv_obj_t *parent, NumberOptions options)
{
    return make<Number>(parent, std::move(options));
}

// --- Rating -------------------------------------------------------------------------------------------------------

Rating::Rating(lv_obj_t *parent, RatingOptions options)
    : Ranged(parent, options.id.empty() && options.label.empty() ? "rating" : options.id, options.label, static_cast<float>(options.value), 0,
             static_cast<float>(options.max), 1, {}, std::move(options.on_change)),
      _icon(options.icon ? options.icon : &icons::star)
{
}

Extent Rating::measure(int)
{
    const int each = theme().metrics.tiny ? 13 : theme().px(56);
    return {each * static_cast<int>(max()), each};
}

void Rating::paint(Painter &p)
{
    const int count = static_cast<int>(max()), each = bounds().h;
    for (int i = 0; i < count; i++) {
        const bool lit = static_cast<float>(i) < value();
        const int cx = i * each + each / 2, cy = bounds().cy(), size = each * 8 / 10;
        const uint32_t color = lit ? readable(theme().colors().primary.color, behind(), 3) : readable(theme().colors().outline, behind(), theme().skin.one_bit() ? 4.5f : 2);
        if (lit) {
            for (const float inner : {0.75f, 0.5f, 0.25f}) {      // Filled by smaller ones inside
                p.icon(*_icon, cx, cy, static_cast<int>(lroundf(static_cast<float>(size) * inner)), color, 2.4f);
            }
        }
        p.icon(*_icon, cx, cy, size, color, theme().metrics.tiny ? 1 : 1.2f);
    }
}

void Rating::tapped(int x, int y)
{
    Ranged::tapped(x, y);
    const float there = static_cast<float>(x / LV_MAX(1, bounds().h) + 1);
    if (enabled()) {
        put(there == value() ? there - 1 : there, false);       // The same star again takes it away
    }
}

Ref<Rating> rating(lv_obj_t *parent, RatingOptions options)
{
    return make<Rating>(parent, std::move(options));
}

// --- Progress -----------------------------------------------------------------------------------------------------

void Showing::set(float value)
{
    _at.go(LV_CLAMP(0.0f, value, 1.0f), theme().normal());
}

static std::string percent(float value)
{
    return number_text(roundf(value * 100), 1, "%");
}

Progress::Progress(lv_obj_t *parent, ProgressOptions options) : Showing(parent, std::move(options.label), options.value), _tone(options.tone)
{
    set_width(options.width);
}

Extent Progress::measure(int width)
{
    const int head = label().empty() ? 0 : head_height(theme());
    return {width == NATURAL ? theme().metrics.column() : width, head + theme().track_width() + (theme().metrics.tiny ? 1 : theme().px(6))};
}

void Progress::paint(Painter &p)
{
    const int head = label().empty() ? 0 : head_height(theme()), high = theme().track_width();
    if (head) {
        slider_head(p, label(), percent(value()), bounds().w, false, theme().metrics.tiny ? 0 : theme().px(2));
    }
    p.track({0, head + (bounds().h - head - high) / 2, bounds().w, high}, 0, at(), theme().tone(_tone).color);
}

Ref<Progress> progress(lv_obj_t *parent, ProgressOptions options)
{
    return make<Progress>(parent, std::move(options));
}

ProgressRing::ProgressRing(lv_obj_t *parent, ProgressRingOptions options) : Showing(parent, {}, options.value), _options(std::move(options))
{
}

Extent ProgressRing::measure(int)
{
    const int size = _options.size ? _options.size : theme().metrics.tiny ? 40 : theme().px(140);
    return {size, size};
}

void ProgressRing::set_text(std::string text)
{
    _options.text = std::move(text);
    invalidate();
}

void ProgressRing::paint(Painter &p)
{
    const int size = bounds().w, width = arc_width(theme(), size), middle = size / 2;
    p.arc_track(middle, middle, middle - 1, width, 0, 360, 0, at(), theme().tone(_options.tone).color);
    const std::string words = _options.text.empty() ? percent(value()) : _options.text;
    const int inner = (size - 2 * width) * 9 / 10;
    const Face &face = theme().metrics.tiny || text_width(theme().fonts.title, words) > inner ? theme().fonts.small : theme().fonts.title;
    p.text(face, words, {middle - inner / 2, 0, inner, size}, Align::Center, theme().colors().background.on);
}

Ref<ProgressRing> progress_ring(lv_obj_t *parent, ProgressRingOptions options)
{
    return make<ProgressRing>(parent, std::move(options));
}

// --- Gauge --------------------------------------------------------------------------------------------------------

Gauge::Gauge(lv_obj_t *parent, GaugeOptions options) : Component(parent, {}, options.label), _options(std::move(options)), _at(*this, _options.value)
{
}

void Gauge::set(float value)
{
    _options.value = value;
    _at.go(LV_CLAMP(_options.min, value, _options.max), theme().slow());
}

Extent Gauge::measure(int)
{
    const int size = _options.size ? _options.size : theme().metrics.tiny ? 60 : theme().px(300);
    return {size, size};
}

void Gauge::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int size = bounds().w, cx = size / 2, cy = size / 2, radius = size / 2 - 1, width = LV_MAX(2, arc_width(t, size) * 2 / 3);
    const float span = LV_MAX(_options.max - _options.min, 0.0001f);
    const auto angle = [&](float value) { return ARC_START + ARC_SWEEP * LV_CLAMP(0.0f, (value - _options.min) / span, 1.0f); };
    if (_options.bands.empty() || t.skin.one_bit()) {
        p.arc(cx, cy, radius, t.skin.one_bit() ? LV_MAX(1, width / 3) : width, ARC_START, ARC_START + ARC_SWEEP, readable(colors.outline, behind(), 2), false);
    }
    float from = _options.min;
    for (const Band &band : _options.bands) {
        if (!t.skin.one_bit()) {
            p.arc(cx, cy, radius, width, angle(from) + (from > _options.min ? 2 : 0), angle(band.to), t.tone(band.tone).color, false);
        }
        from = band.to;
    }
    const int marks = t.metrics.tiny ? 6 : 10;
    for (int i = 0; i <= marks; i++) {
        const float a = ARC_START + ARC_SWEEP * static_cast<float>(i) / static_cast<float>(marks);
        const int outer = radius - width - (t.metrics.tiny ? 1 : t.px(6)), inner = outer - (i % 5 ? t.px(8) : t.px(16));
        p.line(circle_x(cx, outer, a), circle_y(cy, outer, a), circle_x(cx, inner, a), circle_y(cy, inner, a), t.metrics.tiny ? 1 : t.px(i % 5 ? 2 : 4), readable(colors.muted, behind(), 3), false);
    }
    const float a = angle(_at.now());
    const int tip = radius - width - t.px(14), hub = t.metrics.tiny ? 3 : t.px(12);
    const uint32_t needle = t.skin.one_bit() ? 0xFFFFFF : readable(colors.primary.color, behind(), 3);
    p.line(circle_x(cx, -static_cast<float>(hub) * 1.8f, a), circle_y(cy, -static_cast<float>(hub) * 1.8f, a), circle_x(cx, tip, a), circle_y(cy, tip, a), t.metrics.tiny ? 1 : t.px(6), needle);
    p.disc(cx, cy, hub, needle);
    p.disc(cx, cy, hub / 2, colors.background.color);
    const Face &face = t.metrics.tiny ? t.fonts.small : t.fonts.title;
    const int room = size * 6 / 10;
    const int low = t.metrics.tiny ? size - 2 * face.cap : size * 74 / 100;
    p.text(face, number_text(_options.value, _options.step, _options.unit), {cx - room / 2, low, room, face.cap}, Align::Center, colors.background.on);
    if (!label().empty() && !t.metrics.tiny) {
        p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {cx - room / 2, low + face.cap + t.px(12), room, t.fonts.small.cap}, Align::Center, readable(colors.muted, behind()));
    }
}

Ref<Gauge> gauge(lv_obj_t *parent, GaugeOptions options)
{
    return make<Gauge>(parent, std::move(options));
}

// --- Moving -------------------------------------------------------------------------------------------------------

Moving::Moving(lv_obj_t *parent, uint32_t period) : Component(parent, {}, {})
{
    _timer = lv_timer_create([](lv_timer_t *timer) {
        auto *self = static_cast<Moving *>(lv_timer_get_user_data(timer));
        if (self->obj() && lv_obj_is_visible(self->obj())) {
            self->step();
        }
    }, theme().normal() ? period : 250, this);
}

Moving::~Moving()
{
    lv_timer_delete(_timer);
}

Extent Spinner::measure(int)
{
    const int size = theme().icon(_size) * 5 / 4;
    return {size, size};
}

void Spinner::step()
{
    _turn += theme().normal() ? 0.04f : 0.125f;
    _turn -= floorf(_turn);
    invalidate();
}

void Spinner::paint(Painter &p)
{
    p.spinner(bounds().w / 2, bounds().h / 2, bounds().w / 2 - 1, readable(theme().colors().primary.color, behind(), 3), _turn);
}

Ref<Spinner> spinner(lv_obj_t *parent, Size size)
{
    return make<Spinner>(parent, size);
}

Skeleton::Skeleton(lv_obj_t *parent, SkeletonShape shape, int width, int height) : Moving(parent, 80), _shape(shape), _high(height)
{
    set_width(width);
}

Extent Skeleton::measure(int width)
{
    const Theme &t = theme();
    const int high = _high ? _high : _shape == SkeletonShape::Line ? t.fonts.text.cap + (t.metrics.tiny ? 0 : t.px(4)) : t.control(Size::Large);
    return {_shape == SkeletonShape::Circle || width == NATURAL ? high : width, high};
}

void Skeleton::step()
{
    if (theme().normal() && !theme().skin.one_bit()) {
        _phase = (_phase + 1) % 24;
        invalidate();
    }
}

void Skeleton::paint(Painter &p)
{
    const Theme &t = theme();
    const int radius = _shape == SkeletonShape::Circle ? LV_RADIUS_CIRCLE : _shape == SkeletonShape::Line ? t.control_radius(bounds().h) : t.card_radius();
    if (t.skin.one_bit()) {
        p.frame(bounds(), _shape == SkeletonShape::Circle ? radius : 0, 0xFFFFFF, t.metrics.tiny ? 1 : t.stroke());
        p.veil(bounds());
        return;
    }
    const int swell = _phase < 12 ? _phase : 24 - _phase;       // Breathes, all at the same time
    p.rect(bounds(), radius, mix(t.colors().raised.color, t.colors().muted, swell * 3));
}

Ref<Skeleton> skeleton(lv_obj_t *parent, SkeletonShape shape, int width, int height)
{
    return make<Skeleton>(parent, shape, width, height);
}

// --- Stat ---------------------------------------------------------------------------------------------------------

Stat::Stat(lv_obj_t *parent, StatOptions options) : Component(parent, {}, options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void Stat::set(std::string value, std::string change, Tone tone)
{
    _options.value = std::move(value);
    _options.change = std::move(change);
    _options.change_tone = tone;
    resize();
}

static const Face &stat_face(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.title : theme.fonts.display;
}

Extent Stat::measure(int width)
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 3 : t.px(14);
    if (width == NATURAL) {
        const int top = text_width(t.fonts.small, label()) + (_options.icon ? t.icon(Size::Small) + gap : 0);
        const int middle = text_width(stat_face(t), _options.value) + (_options.unit.empty() ? 0 : text_width(t.fonts.text, _options.unit) + gap / 2);
        width = LV_MAX(LV_MAX(top, middle), text_width(t.fonts.small, _options.change)) + 2;
        width = LV_MIN(width, t.metrics.column());
    }
    return {width, t.fonts.small.cap * 2 + stat_face(t).cap + 2 * gap + t.px(6) - (_options.change.empty() ? t.fonts.small.cap + gap : 0)};
}

void Stat::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int gap = t.metrics.tiny ? 3 : t.px(14), w = bounds().w;
    const Face &face = stat_face(t), &small = t.fonts.small;
    const std::string name = t.skin.capitals ? capitals(label()) : label();
    const int icon = _options.icon ? t.icon(Size::Small) + gap / 2 : 0;
    int left = (w - icon - text_width(small, name)) / 2;
    left = LV_MAX(0, left);
    if (_options.icon) {
        p.icon(*_options.icon, left + t.icon(Size::Small) / 2, small.cap / 2 + 1, t.icon(Size::Small), readable(colors.muted, behind()));
    }
    p.text(small, name, {left + icon, 1, w - left - icon, small.cap}, Align::Left, readable(colors.muted, behind()));
    const int top = small.cap + gap + 1;
    const int number = text_width(face, _options.value), unit = _options.unit.empty() ? 0 : text_width(t.fonts.text, _options.unit) + gap / 2;
    const int start = LV_MAX(0, (w - number - unit) / 2);
    p.text(face, _options.value, {start, top, w - unit, face.cap}, Align::Left, colors.background.on);
    if (unit) {     // On the same baseline
        p.text(t.fonts.text, _options.unit, {start + number + gap / 2, top + face.cap - t.fonts.text.cap, unit, t.fonts.text.cap}, Align::Left, readable(colors.muted, behind()));
    }
    if (!_options.change.empty()) {
        p.text(small, _options.change, {0, top + face.cap + gap, w, small.cap}, Align::Center, readable(t.tone(_options.change_tone).color, behind()));
    }
}

Ref<Stat> stat(lv_obj_t *parent, StatOptions options)
{
    return make<Stat>(parent, std::move(options));
}

// --- Sparkline ----------------------------------------------------------------------------------------------------

Sparkline::Sparkline(lv_obj_t *parent, SparklineOptions options) : Component(parent, {}, {}), _options(std::move(options))
{
    set_width(_options.width);
}

void Sparkline::set(std::vector<float> values)
{
    _options.values = std::move(values);
    invalidate();
}

void Sparkline::push(float value)
{
    if (!_options.values.empty()) {
        _options.values.erase(_options.values.begin());
    }
    _options.values.push_back(value);
    invalidate();
}

Extent Sparkline::measure(int width)
{
    return {width == NATURAL ? theme().px(160) : width, _options.height ? _options.height : theme().metrics.tiny ? 20 : theme().px(84)};
}

void Sparkline::paint(Painter &p)
{
    const std::vector<float> &values = _options.values;
    const int count = static_cast<int>(values.size());
    if (count < 2) {
        return;
    }
    const Theme &t = theme();
    const auto [low, high] = std::minmax_element(values.begin(), values.end());
    const float least = _options.bars ? LV_MIN(0.0f, *low) : *low, span = LV_MAX(*high - least, 0.0001f);
    const uint32_t color = readable(t.tone(_options.tone).color, behind(), 3);
    const int dot = t.metrics.tiny ? 1 : t.px(7);
    const Box in = _options.bars ? bounds() : bounds().inset(dot + 1);
    const auto y = [&](int i) { return in.bottom() - 1 - static_cast<int>(lroundf((values[static_cast<size_t>(i)] - least) / span * static_cast<float>(in.h - 1))); };
    if (_options.bars) {
        const int gap = LV_MAX(1, in.w / count / 4);
        for (int i = 0; i < count; i++) {
            const int left = in.w * i / count, right = in.w * (i + 1) / count - gap, top = LV_MIN(y(i), in.bottom() - 2);
            const Box bar = {in.x + left, top, right - left, in.bottom() - top};
            const bool last = i == count - 1;
            if (t.skin.one_bit() && !last) {
                p.frame(bar, 0, color, 1);
            } else {
                p.rect(bar, LV_MIN(t.control_radius(bar.w), t.px(6)), last ? color : mix(behind(), color, 45));
            }
        }
        return;
    }
    for (int i = 1; i < count; i++) {
        p.line(in.x + in.w * (i - 1) / (count - 1), y(i - 1), in.x + in.w * i / (count - 1), y(i), t.metrics.tiny ? 1 : t.px(4), color);
    }
    p.disc(in.right(), y(count - 1), dot, color);
    if (!t.metrics.tiny) {
        p.disc(in.right(), y(count - 1), dot / 2, behind());
    }
}

Ref<Sparkline> sparkline(lv_obj_t *parent, SparklineOptions options)
{
    return make<Sparkline>(parent, std::move(options));
}

} // namespace kit
