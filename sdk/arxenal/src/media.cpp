#include "../media.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// --- Transport ----------------------------------------------------------------------------------------------------

static constexpr struct {
    const char *ending, *word;                      // What it is called in disabled_parts is the ending, too
    Kind kind;
} ROLES[] = {{"-previous", "previous", Kind::Action}, {"-play", "play", Kind::Toggle}, {"-next", "next", Kind::Action}, {"-stop", "stop", Kind::Action}, {"-record", "record", Kind::Toggle}, {"-loop", "loop", Kind::Toggle},
             {"-metronome", "metronome", Kind::Toggle}, {"-tempo", "tempo", Kind::Range}, {"-tap", "tap", Kind::Action}, {"-loop-from", "loop_from", Kind::Range}, {"-loop-to", "loop_to", Kind::Range}};

Transport::Transport(lv_obj_t *parent, TransportOptions options) : Parted(parent, options.id, {}), _options(std::move(options))
{
    _options.resolution = LV_MAX(1, _options.resolution), _options.beats = LV_MAX(1, _options.beats), _options.beat_unit = LV_MAX(1, _options.beat_unit);
    if (_options.tempo) {
        _options.tempo = kept_tempo(std::isfinite(*_options.tempo) ? *_options.tempo : slowest());
    }
    const auto beat = static_cast<int>(musical::ticks_in_beat(signature(), _options.resolution));
    _options.length = LV_MAX(2 * beat, _options.length > 0 ? _options.length : 256 * _options.beats * beat);
    const bool ends = _options.loop_from && _options.loop_to;
    if (ends) {
        _options.loop_from = LV_CLAMP(0, *_options.loop_from, _options.length - beat);
        _options.loop_to = LV_CLAMP(*_options.loop_from + beat, *_options.loop_to, _options.length);
    }
    const bool there[] = {static_cast<bool>(_options.on_previous), true, static_cast<bool>(_options.on_next), static_cast<bool>(_options.on_stop), static_cast<bool>(_options.on_record), static_cast<bool>(_options.on_loop),
                          static_cast<bool>(_options.on_metronome), _options.tempo && _options.on_tempo, _options.tempo && _options.on_tempo && _options.clock, ends && _options.on_loop_ends, ends && _options.on_loop_ends};
    std::vector<ControlPart> parts;
    std::vector<std::vector<int>> places;
    _all_endings = "-previous -play -next";
    for (int i = 0; i < 11; i++) {
        if (!there[i]) {
            continue;
        }
        const Role role = static_cast<Role>(i);
        ControlPart one;
        one.ending = ROLES[i].ending;
        one.label = label_of(role);
        one.kind = ROLES[i].kind;
        one.on = role == Play ? _options.playing : role == Record ? _options.record : role == Loop ? _options.loop : role == Metronome && _options.metronome;
        one.primary = role == Play;
        one.offered = role != Tap;                      // By the time it is here from somewhere else it is another moment
        if (role == Tempo) {
            one.way = tempo_way();
            one.value = *_options.tempo, one.unit = tempo_unit(), one.says = _options.tempo_says;
        } else if (role == LoopFrom || role == LoopTo) {
            one.way = Travel(0, static_cast<float>(_options.length), static_cast<float>(beat));
            one.value = static_cast<float>(role == LoopFrom ? *_options.loop_from : *_options.loop_to);
        }
        if (i > Next) {
            _all_endings += std::string(" ") + ROLES[i].ending;
        }
        places.push_back({static_cast<int>(parts.size())});
        parts.push_back(std::move(one));
        _roles.push_back(role);
    }
    set_parts(std::move(parts), std::move(places));
    set_touchable(true);
}

std::string Transport::label_of(Role role) const { return heard_name(ROLES[role].ending + 1, word(ROLES[role].word)); }

void Transport::parts_renamed()
{
    for (int i = 0; i < count(); i++) {
        piece(i).label = label_of(_roles[static_cast<size_t>(i)]);
    }
}

int Transport::part_for(Role role) const
{
    for (size_t i = 0; i < _roles.size(); i++) {
        if (_roles[i] == role) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void Transport::say(Role role, bool &is, bool on)
{
    if (on == is) {
        return;
    }
    is = on;
    if (const int at = part_for(role); at >= 0) {
        piece(at).on = on;
    }
    invalidate();
    changed();
}

void Transport::set_playing(bool playing)
{
    say(Play, _options.playing, playing);
}

void Transport::set_record(bool on)
{
    say(Record, _options.record, on);
}

void Transport::set_loop(bool on)
{
    say(Loop, _options.loop, on);
}

void Transport::set_metronome(bool on)
{
    say(Metronome, _options.metronome, on);
}

void Transport::set_tempo(float tempo)
{
    if (!_options.tempo || !std::isfinite(tempo)) {
        return;
    }
    _options.tempo = kept_tempo(tempo);
    if (const int at = part_for(Tempo); at >= 0) {
        set_part(at, *_options.tempo);
    }
    invalidate();
}

void Transport::set_tempo_says(Says says)
{
    _options.tempo_says = std::move(says);
    if (const int at = part_for(Tempo); at >= 0) {
        piece(at).says = _options.tempo_says, piece(at).unit = tempo_unit(), piece(at).way = tempo_way();
    }
    _options.tempo ? set_tempo(*_options.tempo) : void();          // Without words there are none below 1
    invalidate();
    changed();
}

// Quarters in a minute are 1 at least, as nothing comes from one to the next at 0. With the app's words the number is its own, and may be any
float Transport::slowest() const
{
    return std::isfinite(_options.slowest) && (!in_bpm() || _options.slowest >= 1) ? _options.slowest : 1;
}

std::string Transport::tempo_unit() const { return !in_bpm() ? std::string() : _options.tempo_unit ? *_options.tempo_unit : word("bpm"); }

float Transport::kept_tempo(float tempo) const
{
    return LV_CLAMP(slowest(), tempo, LV_MAX(slowest(), _options.fastest));
}

Travel Transport::tempo_way() const
{
    return Travel(slowest(), LV_MAX(slowest(), _options.fastest), _options.tempo_step);
}

// The button to tap the tempo has no name of its own: it is another way to set that
bool Transport::can_use(int stop) const
{
    const int tempo = part_for(Tempo);
    return Parted::can_use(stop) && !(stop < places() && _roles[static_cast<size_t>(first_in(stop))] == Tap && tempo >= 0 && !usable(tempo));
}

std::string Transport::tempo_text() const
{
    const Travel way = tempo_way();
    return _options.tempo_says.own(*_options.tempo, [&](float one) { return within(way.min(), one, way.max(), NAN); }).value_or(number_text(*_options.tempo, _options.tempo_step, tempo_unit()));
}

void Transport::set_position(std::optional<int> ticks)
{
    const bool before = _options.position.has_value();
    _options.position = ticks;
    before == ticks.has_value() ? invalidate() : resize();
}

void Transport::set_loop_ends(int from, int to)
{
    if (!_options.loop_from || !_options.loop_to) {
        return;
    }
    const auto beat = static_cast<int>(musical::ticks_in_beat(signature(), _options.resolution));
    _options.loop_from = LV_CLAMP(0, from, _options.length - beat);
    _options.loop_to = LV_CLAMP(*_options.loop_from + beat, to, _options.length);
    if (part_for(LoopFrom) >= 0) {
        set_part(part_for(LoopFrom), static_cast<float>(*_options.loop_from)), set_part(part_for(LoopTo), static_cast<float>(*_options.loop_to));
    }
    invalidate();
}

void Transport::tap(int64_t ms)
{
    const int at = part_for(Tempo);
    if (const std::optional<float> tempo = _taps.tap(ms); tempo && at >= 0 && enabled() && usable(at)) {
        put(at, *tempo);
    }
}

void Transport::part_pressed(int index)
{
    switch (_roles[static_cast<size_t>(index)]) {
    case Previous: call(_options.on_previous); break;
    case Next: call(_options.on_next); break;
    case Stop: call(_options.on_stop); break;
    case Tap: tap(_options.clock()); break;
    default: break;
    }
}

void Transport::part_changed(int index)
{
    const ControlPart &one = piece(index);
    switch (_roles[static_cast<size_t>(index)]) {
    case Play: call(_options.on_play, _options.playing = one.on); break;
    case Record: call(_options.on_record, _options.record = one.on); break;
    case Loop: call(_options.on_loop, _options.loop = one.on); break;
    case Metronome: call(_options.on_metronome, _options.metronome = one.on); break;
    case Tempo:
        _options.tempo = one.value;
        call(_options.on_tempo, one.value);
        break;
    default:
        _options.loop_from = static_cast<int>(piece(part_for(LoopFrom)).value), _options.loop_to = static_cast<int>(piece(part_for(LoopTo)).value);
        call(_options.on_loop_ends, *_options.loop_from, *_options.loop_to);
        break;
    }
}

float Transport::kept(int index, float value) const
{
    const auto beat = static_cast<float>(musical::ticks_in_beat(signature(), _options.resolution));
    const Role role = _roles[static_cast<size_t>(index)];
    return role == LoopFrom ? LV_MIN(value, piece(part_for(LoopTo)).value - beat) : role == LoopTo ? LV_MAX(value, piece(part_for(LoopFrom)).value + beat) : value;
}

std::string Transport::place_text(int ticks, bool all) const
{
    return musical::text_of(musical::place_of(ticks, signature(), _options.resolution), all);
}

std::string Transport::part_says(int index, float value) const
{
    const Role role = _roles[static_cast<size_t>(index)];
    return role == LoopFrom || role == LoopTo ? place_text(static_cast<int>(value), false) : std::string();
}

std::string Transport::reads() const
{
    std::vector<std::string> all;
    if (_options.position) {
        all.push_back(word("name_and_value", {{"name", word("position")}, {"value", place_text(*_options.position, true)}}));
        if (in_bpm()) {
            all.push_back(clock_text(static_cast<float>(musical::ms_of_ticks(*_options.position, static_cast<double>(*_options.tempo), _options.resolution) / 1000)));
        }
    }
    if (_options.tempo) {
        all.push_back(tempo_text().empty() ? word("not_known") : tempo_text());
    }
    if (_options.loop_from && _options.loop_to) {
        all.push_back(word("name_and_value", {{"name", label_of(Loop)}, {"value", word("low_to_high", {{"low", place_text(*_options.loop_from, false)}, {"high", place_text(*_options.loop_to, false)}})}}));
    }
    return joined(all);
}

// --- Where it all is: up to five rows below each other

int Transport::main_width() const
{
    const Theme &t = theme();
    const int large = t.control(Size::Large), small = t.control(Size::Medium), gap = t.metrics.tiny ? 6 : t.px(22);
    return large + (_options.on_previous ? small + gap : 0) + (_options.on_next ? small + gap : 0);
}

std::vector<int> Transport::in_row(int row) const
{
    std::vector<int> all;
    for (int i = 0; i < count(); i++) {
        const Role role = _roles[static_cast<size_t>(i)];
        const int its = role <= Next ? 1 : role <= Metronome ? 2 : role <= Tap ? 3 : 4;
        if (its == row) {
            all.push_back(i);
        }
    }
    return all;
}

bool Transport::has_row(int row) const
{
    return row == 0 ? _options.position.has_value() : row == 3 ? _options.tempo.has_value() : row == 4 ? _options.loop_from && _options.loop_to : row == 5 || !in_row(row).empty();
}

int Transport::row_top(int row) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 2 : t.px(16), line = sizes::TRANSPORT_LINE.of(t);
    const int highs[] = {!in_bpm() ? (tiny ? t.fonts.small.cap : t.fonts.title.cap) + 2 : tiny ? 2 * t.fonts.small.cap + 4 : t.fonts.title.cap + t.fonts.small.cap + t.px(20), t.control(Size::Large) + edge_height(t), t.control(Size::Medium), line, line};
    int y = 0;
    for (int i = 0; i < row && i < 5; i++) {
        y += has_row(i) ? highs[i] + (i + 1 == row && row == 5 ? 0 : gap) : 0;
    }
    if (row == 5) {                                     // Without the gap after the last one
        int last = 4;
        while (last > 0 && !has_row(last)) {
            last--;
        }
        y = row_top(last) + highs[last];
    }
    return y;
}

Extent Transport::measure(int)
{
    const Theme &t = theme();
    bool more = false;
    for (const int row : {0, 2, 3, 4}) {
        more = more || has_row(row);
    }
    return {more ? LV_MAX(main_width(), LV_MIN(t.metrics.column(), t.metrics.tiny ? 120 : t.px(340))) : main_width(), row_top(5)};
}

Box Transport::stop_box(int stop) const
{
    const Theme &t = theme();
    const int index = first_in(stop);
    if (index < 0) {
        return {0, 0, 1, 1};
    }
    const bool tiny = t.metrics.tiny;
    const Role role = _roles[static_cast<size_t>(index)];
    const int large = t.control(Size::Large), small = t.control(Size::Medium), gap = tiny ? 6 : t.px(22);
    const int left = LV_MAX(0, bounds().w - main_width()) / 2, middle = left + (_options.on_previous ? small + gap : 0), line = sizes::TRANSPORT_LINE.of(t);
    switch (role) {
    case Previous: return {left, row_top(1) + (large - small) / 2, small, small};
    case Play: return {middle, row_top(1), large, large + edge_height(t)};
    case Next: return {middle + large + gap, row_top(1) + (large - small) / 2, small, small};
    default: break;
    }
    const int row = role <= Metronome ? 2 : role <= Tap ? 3 : 4, apart = tiny ? 2 : t.px(16);
    const std::vector<int> all = in_row(row);
    const int at = static_cast<int>(std::find(all.begin(), all.end(), index) - all.begin()), count = static_cast<int>(all.size());
    if (row == 2) {
        const int wide = count * small + (count - 1) * apart;
        return {(bounds().w - wide) / 2 + at * (small + apart), row_top(2), small, small};
    }
    const int tap = role == Tap || (row == 3 && count > 1) ? (tiny ? 28 : t.px(100)) : 0;
    if (row == 3) {
        return role == Tap ? Box{bounds().w - tap, row_top(3), tap, line} : Box{0, row_top(3), bounds().w - (tap ? tap + apart : 0), line};
    }
    const int half = (bounds().w - apart) / 2;
    return {at * (half + apart), row_top(4), half, line};
}

int Transport::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), first_in(stop) >= 0 && piece(first_in(stop)).kind == Kind::Range ? theme().px(16) : 1000);
}

void Transport::tapped(int x, int y)
{
    for (int i = 0; i < stops(); i++) {
        const Box box = stop_box(i);
        const int index = first_in(i);
        if (enabled() && piece(index).kind == Kind::Range && box.contains(x, y)) {      // A step at each end, as with a number
            if (!hold_part(index)) {
                return;
            }
            const int by = x < box.x + box.w / 4 ? -1 : x >= box.right() - box.w / 4 ? 1 : 0;
            if (by) {
                put(index, piece(index).way.moved(piece(index).value, by));
            }
            return;
        }
    }
    Component::tapped(x, y);
}

void Transport::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    if (_options.position) {
        const Face &face = tiny ? t.fonts.small : t.fonts.title;
        p.text(face, place_text(*_options.position, true), {0, 0, bounds().w, face.cap + 2}, Align::Center, ink);
        if (in_bpm()) {
            const double seconds = musical::ms_of_ticks(*_options.position, static_cast<double>(*_options.tempo), _options.resolution) / 1000;
            p.text(t.fonts.small, clock_text(static_cast<float>(LV_MAX(0.0, seconds))), {0, face.cap + (tiny ? 3 : t.px(14)), bounds().w, t.fonts.small.cap + 1}, Align::Center, muted);
        }
    }
    static const Icon *const signs[] = {&icons::previous, nullptr, &icons::next, &icons::stop, &icons::record, &icons::repeat, &icons::metronome};
    const auto button = [&](int i) {
        const int index = first_in(i);
        const Role role = _roles[static_cast<size_t>(index)];
        const uint8_t now = pressed_stop() == i && can_use(i) ? state() & PRESSED : 0;
        const Box box = stop_box(i);
        if (role <= Metronome) {
            const bool main = role <= Next, on = piece(index).on;
            const Look look = control_look(t, role == Play || (!main && on) ? Variant::Solid : main ? Variant::Ghost : bit ? Variant::Outline : Variant::Soft, role == Play ? Tone::Primary : role == Record && on ? Tone::Danger : on ? Tone::Primary : Tone::Neutral, now, behind());
            const Box in = p.box(box, stop_radius(i), look);
            const int size = tiny ? 11 : in.h * (role == Play ? 46 : main ? 52 : 44) / 100;
            const Icon &sign = role == Play ? _options.playing ? icons::pause : icons::play : *signs[role];
            role == Stop || role == Record ? paint_sign(p, sign, in.cx(), in.cy(), size, look.ink) : p.icon(sign, in.cx(), in.cy(), size, look.ink);
            return;
        }
        Look look = control_look(t, bit ? Variant::Outline : Variant::Soft, Tone::Neutral, now, behind());
        look.deep = false;
        p.box(box, stop_radius(i), look);
        const uint32_t ground = look.filled ? look.fill : behind();
        if (role == Tap) {
            p.text(t.body(), word("tap"), box, Align::Center, look.ink);
            return;
        }
        const ControlPart &one = piece(index);
        const int size = tiny ? 7 : t.icon(Size::Small) * 7 / 10, side = tiny ? 5 : t.px(20);
        const uint32_t sign = bit ? 0xFFFFFF : readable(t.colors().primary.color, ground, 3);
        const auto goes = [&](int by) { return kept(index, one.way.moved(one.value, by)) != one.value; };
        p.icon(icons::minus, box.x + side, box.cy(), size, goes(-1) ? sign : no_further(look.ink, t, ground), 1.3f), p.icon(icons::plus, box.right() - side, box.cy(), size, goes(1) ? sign : no_further(look.ink, t, ground), 1.3f);
        p.text(t.body(), written(index), {box.x + 2 * side, box.y, box.w - 4 * side, box.h}, Align::Center, in_hand() == index ? readable(t.colors().primary.color, ground) : look.ink);
    };
    for (int i = 0; i < stops(); i++) {
        paint_part(p, can_use(i), stop_box(i), [&] { button(i); });
    }
    if (_options.tempo && part_for(Tempo) < 0) {        // They only show
        p.text(t.body(), tempo_text(), {0, row_top(3), bounds().w, sizes::TRANSPORT_LINE.of(t)}, Align::Center, ink);
    }
    if (_options.loop_from && _options.loop_to && part_for(LoopFrom) < 0) {
        p.text(t.body(), word("low_to_high", {{"low", place_text(*_options.loop_from, false)}, {"high", place_text(*_options.loop_to, false)}}), {0, row_top(4), bounds().w, sizes::TRANSPORT_LINE.of(t)}, Align::Center, ink);
    }
}

Ref<Transport> transport(lv_obj_t *parent, TransportOptions options)
{
    return make_with<Transport>(parent, std::move(options));
}

// --- NowPlaying ---------------------------------------------------------------------------------------------------

std::string clock_text(float seconds)
{
    const int all = LV_MAX(0, to_whole(floorf(seconds))), rest = all % 60;
    return std::to_string(all / 60) + (rest < 10 ? ":0" : ":") + std::to_string(rest);
}

NowPlaying::NowPlaying(lv_obj_t *parent, NowPlayingOptions options) : Component(parent, options.transport.id + "-position", word("position")), _options(std::move(options))
{
    set_touchable(true);
    _options.seconds = std::isfinite(_options.seconds) ? LV_MAX(0.0f, _options.seconds) : 0;
    _options.at = within(0, _options.at, _options.seconds, 0);
    _buttons = arx::transport(obj(), _options.transport);
}

void NowPlaying::set_track(std::string title, std::string artist, float seconds, const lv_image_dsc_t *picture)
{
    _options.title = std::move(title);
    _options.artist = std::move(artist);
    _options.seconds = std::isfinite(seconds) ? LV_MAX(0.0f, seconds) : 0;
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
    if (!waits(0, [this, at] { set_at(at); })) {        // Who seeks isn't pulled back by what plays meanwhile
        place(at);
    }
}

void NowPlaying::place(float at)
{
    at = within(0, at, _options.seconds, _options.at);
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

void NowPlaying::enabled_changed()
{
    if (_buttons) {
        _buttons->set_enabled(enabled(), why_disabled());
    }
}

void NowPlaying::put(float at)
{
    at = LV_CLAMP(0.0f, at, _options.seconds);
    if (at != _options.at) {
        place(at);
        changed();
        outdated();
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
                p.disc(circle_x(middle, from, angle), circle_y(cy, from, angle), wide / 2 + t.px(5), position_handle(t));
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
        const Look look = art_look(t, behind());
        if (look.filled) {
            p.rect(art, radius, look.fill);
        } else {
            p.frame(art, radius, look.line, look.border);
        }
        p.icon(icons::music, art.cx(), art.cy(), cover * 45 / 100, look.ink);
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
    if (!take_dial(0, true)) {
        return true;
    }
    const float at = there(touch.x, touch.y);
    finger_has();
    if (at >= 0 && fabsf(at - _options.at) < _options.seconds / 2) {     // Not over the top from the end to the start
        put(at);
    }
    return true;
}

void NowPlaying::tapped(int x, int y)
{
    const float at = enabled() ? there(x, y) : -1;
    if (at < 0) {
        stage()->tapped_beside();
        return;
    }
    if (take_dial(0, true)) {
        put(at);
    }
}

void NowPlaying::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        Affordance one = about(Kind::Range);
        one.value = _options.at;
        one.max = _options.seconds;
        one.step = 5;
        one.unit = "s";
        one.passing = true;
        to.push_back(std::move(one));
    }
}

Result NowPlaying::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Nudge) {
        if (LV_CLAMP(0.0f, _options.at + static_cast<float>(operation.delta) * 5, _options.seconds) == _options.at) {
            return Result::NoEffect;
        }
        turned(operation.delta);
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    put(operation.value);
    return Result::Done;
}

Ref<NowPlaying> now_playing(lv_obj_t *parent, NowPlayingOptions options)
{
    return make_with<NowPlaying>(parent, std::move(options));
}

} // namespace arx
