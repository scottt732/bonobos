#include "../media.hpp"

#include <cmath>

namespace kit {

// --- Transport ----------------------------------------------------------------------------------------------------

Transport::Transport(lv_obj_t *parent, TransportOptions options) : Component(parent, options.id, {}), _options(std::move(options))
{
    set_touchable(true);
}

void Transport::set_playing(bool playing)
{
    if (playing != _options.playing) {
        _options.playing = playing;
        invalidate();
        changed();
    }
}

Extent Transport::measure(int)
{
    const Theme &t = theme();
    const int large = t.control(Size::Large), small = t.control(Size::Medium), gap = t.metrics.tiny ? 6 : t.px(22);
    return {large + (_options.on_previous ? small + gap : 0) + (_options.on_next ? small + gap : 0), large + edge_height(t)};
}

Box Transport::stop_box(int stop) const
{
    const Theme &t = theme();
    const int large = t.control(Size::Large), small = t.control(Size::Medium), gap = t.metrics.tiny ? 6 : t.px(22);
    const int middle = _options.on_previous ? small + gap : 0;
    switch (role(stop)) {
    case 0: return {0, (large - small) / 2, small, small};
    case 1: return {middle, 0, large, large + edge_height(t)};
    default: return {middle + large + gap, (large - small) / 2, small, small};
    }
}

void Transport::activate(int stop)
{
    switch (role(stop)) {
    case 0: call(_options.on_previous); break;
    case 1:
        set_playing(!_options.playing);
        call(_options.on_play, _options.playing);
        break;
    default: call(_options.on_next); break;
    }
}

void Transport::paint(Painter &p)
{
    for (int i = 0; i < stops(); i++) {
        const int what = role(i);
        const uint8_t now = pressed_stop() == i ? state() & PRESSED : 0;
        const Look look = control_look(theme(), what == 1 ? Variant::Solid : Variant::Ghost, what == 1 ? Tone::Primary : Tone::Neutral, now, behind());
        const Box in = p.box(stop_box(i), stop_radius(i), look);
        const int size = theme().metrics.tiny ? 11 : in.h * (what == 1 ? 46 : 52) / 100;
        p.icon(what == 0 ? icons::previous : what == 2 ? icons::next : _options.playing ? icons::pause : icons::play, in.cx(), in.cy(), size, look.ink);
    }
}

void Transport::describe(std::vector<Affordance> &to) const
{
    static const char *const ids[] = {"-previous", "-play", "-next"};
    for (int i = 0; i < stops(); i++) {
        const int what = role(i);
        Affordance one = about(Kind::Action);
        one.id += ids[what];
        one.label = what == 0 ? "Previous" : what == 2 ? "Next" : _options.playing ? "Pause" : "Play";
        one.primary = what == 1;
        to.push_back(std::move(one));
    }
}

Result Transport::perform(const std::string &which, const Operation &operation)
{
    if (operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    const int what = which == id() + "-previous" ? 0 : which == id() + "-next" ? 2 : 1;
    activate(what - role(0));
    return Result::Done;
}

Ref<Transport> transport(lv_obj_t *parent, TransportOptions options)
{
    return make<Transport>(parent, std::move(options));
}

// --- NowPlaying ---------------------------------------------------------------------------------------------------

std::string clock_text(float seconds)
{
    const int all = LV_MAX(0, static_cast<int>(seconds)), rest = all % 60;
    return std::to_string(all / 60) + (rest < 10 ? ":0" : ":") + std::to_string(rest);
}

NowPlaying::NowPlaying(lv_obj_t *parent, NowPlayingOptions options) : Component(parent, options.transport.id + "-position", "Position"), _options(std::move(options))
{
    set_touchable(true);
    _buttons = kit::transport(obj(), _options.transport);
}

void NowPlaying::set_track(std::string title, std::string artist, float seconds, const lv_image_dsc_t *picture)
{
    _options.title = std::move(title);
    _options.artist = std::move(artist);
    _options.seconds = seconds;
    _options.at = 0;
    _options.picture = picture;
    invalidate();
    changed();
}

static int edge(const Theme &theme)
{
    return theme.metrics.tiny ? 1 : theme.px(theme.metrics.round ? 14 : 24);
}

static int ring_width(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : LV_MIN(theme.track_width(), theme.px(12));
}

// Where the position starts and ends on a round screen: all around, or beside what the system has at the top
float NowPlaying::start() const
{
    const float radius = static_cast<float>(bounds().w) / 2 - static_cast<float>(edge(theme())), up = static_cast<float>(bounds().h) / 2 - static_cast<float>(theme().metrics.inset_top);
    if (up >= radius || up <= 0) {
        return 0;
    }
    return atan2f(sqrtf(radius * radius - up * up), up) * 180 / 3.14159265f + 2;
}

void NowPlaying::set_at(float at)
{
    at = LV_CLAMP(0.0f, at, _options.seconds);
    if (static_cast<int>(at) == static_cast<int>(_options.at) && fabsf(at - _options.at) < 1) {
        _options.at = at;
        return;                 // Nothing to see yet
    }
    const float before = _options.at;
    _options.at = at;
    const Theme &t = theme();
    if (t.metrics.round && _options.seconds > 0) {
        const int middle = bounds().w / 2, margin = t.px(20);
        invalidate(arc_box(middle, middle, middle - edge(t) - ring_width(t) / 2, start() + (360 - 2 * start()) * before / _options.seconds, start() + (360 - 2 * start()) * at / _options.seconds, margin));
        invalidate({bounds().w / 4, bounds().h * 80 / 100, bounds().w / 2, t.px(50)});
    } else {
        invalidate();
    }
}

void NowPlaying::set_playing(bool playing)
{
    if (_buttons) {
        _buttons->set_playing(playing);
    }
}

void NowPlaying::put(float at)
{
    at = LV_CLAMP(0.0f, at, _options.seconds);
    if (at != _options.at) {
        set_at(at);
        changed();
        call(_options.on_seek, at);
    }
}

void NowPlaying::turned(int steps)
{
    put(_options.at + static_cast<float>(steps) * 5);
}

Box NowPlaying::stop_box(int) const
{
    const Theme &t = theme();
    if (t.metrics.round) {
        return bounds().inset(edge(t) + ring_width(t) + t.px(12));
    }
    const int high = t.metrics.tiny ? 6 : t.px(30);
    return {edge(t), bounds().h - high - edge(t), bounds().w - 2 * edge(t), high};
}

int NowPlaying::stop_radius(int) const
{
    return theme().metrics.round ? LV_RADIUS_CIRCLE : theme().control_radius(stop_box(0).h);
}

Extent NowPlaying::measure(int)
{
    const Metrics &m = theme().metrics;
    if (_buttons && _buttons->obj()) {
        lv_obj_align(_buttons->obj(), LV_ALIGN_CENTER, 0, m.tiny ? 12 : theme().px(98));
    }
    return {m.width, m.height};
}

void NowPlaying::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const Metrics &m = t.metrics;
    const bool tiny = m.tiny;
    const int middle = bounds().w / 2, cy = bounds().h / 2;
    const uint32_t color = colors.primary.color;
    if (_options.seconds > 0) {
        const float done = _options.at / _options.seconds;
        if (m.round) {
            const int radius = middle - edge(t), wide = ring_width(t);
            p.arc_track(middle, cy, radius, wide, start(), 360 - 2 * start(), 0, done, color);
            if (stops()) {
                const float angle = start() + (360 - 2 * start()) * done, from = static_cast<float>(radius) - static_cast<float>(wide) / 2;
                p.disc(circle_x(middle, from, angle), circle_y(cy, from, angle), wide / 2 + t.px(5), t.skin.one_bit() ? 0xFFFFFF : readable(colors.background.on, color, 1.5f));
            }
        } else if (tiny) {
            const Box line = stop_box(0);
            p.rect({line.x, line.cy(), line.w, 1}, 0, colors.outline);
            p.rect({line.x, line.cy() - 1, static_cast<int>(static_cast<float>(line.w) * done), 3}, 0, color);
        } else {
            const Box line = stop_box(0);
            p.track({line.x, line.cy() - ring_width(t) / 2, line.w, ring_width(t)}, 0, done, color);
        }
        if (!tiny) {
            p.text(t.fonts.small, clock_text(_options.at) + " / " + clock_text(_options.seconds), {bounds().w / 4, bounds().h * 85 / 100 - t.px(16), bounds().w / 2, t.px(32)}, Align::Center,
                   readable(colors.muted, behind()));
        }
    }
    const int width = m.round ? m.free_width(cy - t.px(40), cy + t.px(40)) - t.px(110) : bounds().w - 2 * m.pad;
    if (tiny) {
        p.text(t.fonts.small, _options.title, {2, 2, bounds().w - 4, t.fonts.small.cap + 3}, Align::Center, colors.background.on);
        p.text(t.fonts.small, _options.artist, {2, t.fonts.small.cap + 7, bounds().w - 4, t.fonts.small.cap + 3}, Align::Center, colors.background.on);
        return;
    }
    const int cover = t.px(118), top = cy - t.px(176);
    const Box art = {middle - cover / 2, top, cover, cover};
    const int radius = LV_MIN(t.card_radius(), cover / 5);
    if (_options.picture) {
        p.picture(*_options.picture, art, radius);
    } else {
        if (t.skin.one_bit() || t.skin.surface == Surface::Hairline) {
            p.frame(art, radius, t.skin.one_bit() ? 0xFFFFFF : colors.outline, t.stroke());
        } else {
            p.rect(art, radius, mix(behind(), color, 24));
        }
        p.icon(icons::music, art.cx(), art.cy(), cover * 45 / 100, readable(color, t.skin.one_bit() ? 0 : mix(behind(), color, 24), 3));
    }
    p.text(t.fonts.title, _options.title, {middle - width / 2, cy - t.px(38), width, t.fonts.title.cap + t.px(12)}, Align::Center, colors.background.on);
    p.text(t.fonts.small, _options.artist, {middle - width / 2, cy + t.px(8), width, t.fonts.small.cap + t.px(8)}, Align::Center, readable(colors.muted, behind()));
}

float NowPlaying::there(int x, int y) const
{
    if (!stops()) {
        return -1;
    }
    if (!theme().metrics.round) {
        const Box line = stop_box(0);
        return line.inset(0, -theme().px(10)).contains(x, y) ? _options.seconds * static_cast<float>(x - line.x) / static_cast<float>(line.w) : -1;
    }
    const float middle = static_cast<float>(bounds().w) / 2, dx = static_cast<float>(x) - middle, dy = static_cast<float>(y) - middle;
    if (sqrtf(dx * dx + dy * dy) < middle - static_cast<float>(theme().px(56))) {
        return -1;
    }
    float angle = atan2f(dx, -dy) * 180 / 3.14159265f;
    if (angle < 0) {
        angle += 360;
    }
    return _options.seconds * LV_CLAMP(0.0f, (angle - start()) / (360 - 2 * start()), 1.0f);
}

bool NowPlaying::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag || there(touch.x - touch.dx, touch.y - touch.dy) < 0) {
        return false;
    }
    stage()->focus(this, 0, true);
    const float at = there(touch.x, touch.y);
    if (at >= 0 && fabsf(at - _options.at) < _options.seconds / 2) {     // Not over the top from the end to the start
        put(at);
    }
    return true;
}

void NowPlaying::tapped(int x, int y)
{
    const float at = there(x, y);
    if (at < 0) {
        stage()->tapped_beside();
        return;
    }
    stage()->focus(this, 0, true);
    put(at);
}

void NowPlaying::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        Affordance one = about(Kind::Range);
        one.value = _options.at;
        one.max = _options.seconds;
        one.step = 5;
        one.unit = "s";
        to.push_back(std::move(one));
    }
}

Result NowPlaying::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Nudge) {
        turned(operation.delta);
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!std::isfinite(operation.value)) {
        return Result::BadArguments;
    }
    put(operation.value);
    return Result::Done;
}

Ref<NowPlaying> now_playing(lv_obj_t *parent, NowPlayingOptions options)
{
    return make<NowPlaying>(parent, std::move(options));
}

} // namespace kit
