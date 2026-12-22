#include "../choose.hpp"
#include "../overlay.hpp"

#include <cmath>

namespace kit {

static int words_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 4 : theme.px(14);
}

static const Face &body(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.small : theme.fonts.text;
}

int around(int index, int count)
{
    return count <= 0 ? 0 : (index % count + count) % count;
}

// The items an affordance has room for
static void window_of(Affordance &one, int count, int now, const std::function<Item(int)> &item)
{
    const int from = LV_MAX(0, now - 50), to = LV_MIN(count, from + 101);
    for (int i = from; i < to; i++) {
        one.items.push_back(item(i));
    }
    one.items_start = from;
    one.focused = count ? now : -1;
    one.total = count;
}

// --- Fling --------------------------------------------------------------------------------------------------------

void Fling::down(float at)
{
    _start = _at = at;
    _speed = 0;
    _last = 0;
    _when = lv_tick_get();
}

float Fling::drag(int delta, int pitch, int count, bool loops)
{
    float at = _start - static_cast<float>(delta) / static_cast<float>(LV_MAX(1, pitch));
    const float end = static_cast<float>(count - 1);
    if (!loops && at < 0) {
        at *= 0.35f;                    // Beyond the end it only gives a little
    } else if (!loops && at > end) {
        at = end + (at - end) * 0.35f;
    }
    const uint32_t now = lv_tick_get(), gap = now - _when;
    if (gap > 0) {
        const float speed = -static_cast<float>(delta - _last) / static_cast<float>(pitch) / static_cast<float>(gap);
        _speed = _speed * 0.4f + speed * 0.6f;
        _last = delta;
        _when = now;
    }
    _at = at;
    return at;
}

float Fling::up(int count, bool loops) const
{
    const float far = lv_tick_elaps(_when) > 80 ? 0 : LV_CLAMP(-12.0f, _speed * 220, 12.0f);
    const float to = roundf(_at + far);
    return loops ? to : LV_CLAMP(0.0f, to, static_cast<float>(count - 1));
}

// --- Tabs ---------------------------------------------------------------------------------------------------------

Tabs::Tabs(lv_obj_t *parent, TabsOptions options)
    : Choosing(parent, std::move(options.id), std::move(options.label), std::move(options.choices), options.chosen, std::move(options.on_change)),
      _at(*this, static_cast<float>(LV_MAX(0, options.chosen))), _scroll(*this, 0)
{
    set_width(options.width);
}

Extent Tabs::measure(int width)
{
    const Theme &t = theme();
    const int pad = t.metrics.tiny ? 3 : t.px(16), high = t.control(Size::Medium);
    _whole = 0;
    _parts.clear();
    for (const Choice &choice : choices()) {
        const int words = choice.label.empty() ? 0 : text_width(body(t), choice.label);
        const int icon = choice.icon ? t.icon(Size::Small) + (words ? words_gap(t) / 2 : 0) : 0;
        _parts.push_back({_whole, 0, words + icon + 2 * pad, high});
        _whole += _parts.back().w;
    }
    const int have = width == NATURAL ? LV_MIN(_whole, t.metrics.column()) : width;
    if (_whole < have && !_parts.empty()) {
        const int more = (have - _whole) / static_cast<int>(_parts.size());
        for (size_t i = 0; i < _parts.size(); i++) {
            _parts[i].x += more * static_cast<int>(i);
            _parts[i].w += more;
        }
        _whole = have;
    }
    const float most = static_cast<float>(_whole - have);
    if (_scroll.now() > most) {
        _scroll.jump(most);
    }
    return {have, high};
}

Box Tabs::stop_box(int stop) const
{
    if (static_cast<size_t>(stop) >= _parts.size()) {
        return {};
    }
    Box box = _parts[static_cast<size_t>(stop)];
    box.x -= static_cast<int>(lroundf(_scroll.now()));
    return box.inset(0, theme().metrics.tiny ? 0 : theme().px(6));
}

void Tabs::aim(int stop)
{
    if (stop >= 0 && static_cast<size_t>(stop) < _parts.size() && _whole > bounds().w) {
        const float to = static_cast<float>(_parts[static_cast<size_t>(stop)].cx()) - static_cast<float>(bounds().w) / 2;
        _scroll.go(LV_CLAMP(0.0f, to, static_cast<float>(_whole - bounds().w)), theme().normal());
    }
}

void Tabs::stop_reached(int stop)
{
    aim(stop);
}

void Tabs::moved()
{
    _at.go(static_cast<float>(LV_MAX(0, chosen())), theme().quick() * 3 / 2);
    aim(chosen());
}

bool Tabs::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _from = _scroll.now();
    } else if (touch.phase == Touch::Drag && _whole > bounds().w && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        _scroll.jump(LV_CLAMP(0.0f, _from - static_cast<float>(touch.dx), static_cast<float>(_whole - bounds().w)));
        return true;
    }
    return false;
}

void Tabs::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    if (_parts.empty()) {
        return;
    }
    const int scrolled = static_cast<int>(lroundf(_scroll.now())), high = bounds().h, line = t.metrics.tiny ? 1 : LV_MAX(3, t.px(5));
    const int pad = t.metrics.tiny ? 3 : t.px(16);
    p.rect({0, high - LV_MAX(1, t.px(2)), bounds().w, LV_MAX(1, t.px(2))}, 0, mix(behind(), colors.outline, t.skin.one_bit() ? 100 : 60));
    // The line under it goes from one tab to the next, as wide as the words over it
    const float at = LV_CLAMP(0.0f, _at.now(), static_cast<float>(_parts.size() - 1));
    const Box &a = _parts[static_cast<size_t>(at)], &b = _parts[LV_MIN(_parts.size() - 1, static_cast<size_t>(at) + 1)];
    const float part = at - floorf(at);
    const int left = a.x + static_cast<int>(static_cast<float>(b.x - a.x) * part) + pad / 2, wide = a.w + static_cast<int>(static_cast<float>(b.w - a.w) * part) - pad;
    const uint32_t primary = readable(colors.primary.color, behind(), 3);
    if (chosen() >= 0) {
        if (t.skin.surface == Surface::Glow) {
            p.rect({left - scrolled, high - line - t.px(5), wide, line + t.px(5)}, 0, primary, 25);
        }
        p.rect({left - scrolled, high - line, wide, line}, t.control_radius(line), primary);
    }
    for (int i = 0; i < Choosing::stops(); i++) {
        Box box = _parts[static_cast<size_t>(i)];
        box.x -= scrolled;
        if (box.right() < 0 || box.x > bounds().w) {
            continue;
        }
        const Choice &choice = choices()[static_cast<size_t>(i)];
        const bool on = i == chosen(), pressed = pressed_stop() == i && (state() & PRESSED);
        const uint32_t color = on ? readable(t.skin.surface == Surface::Flat || t.skin.surface == Surface::Chunky ? colors.background.on : colors.primary.color, behind())
                                  : readable(pressed ? colors.background.on : colors.muted, behind());
        const int words = choice.label.empty() ? 0 : text_width(body(t), choice.label), size = t.icon(Size::Small);
        const int icon = choice.icon ? size + (words ? words_gap(t) / 2 : 0) : 0;
        const int start = box.x + (box.w - words - icon) / 2;
        if (choice.icon) {
            p.icon(*choice.icon, start + size / 2, box.cy(), size, color);
        }
        p.text(body(t), choice.label, {start + icon, 0, words + 1, high - line}, Align::Left, color);
    }
    // There is more on this side
    const int beyond = focus_reach(t), soft = t.px(34);
    for (const bool after : {false, true}) {
        if (after ? scrolled < _whole - bounds().w : scrolled > 0) {
            p.rect({after ? bounds().w : -beyond, 0, beyond, high}, 0, behind());
            if (!t.skin.one_bit()) {
                p.fade({after ? bounds().w - soft : 0, 0, soft, high}, behind(), after ? Side::Right : Side::Left);
            }
        }
    }
}

Ref<Tabs> tabs(lv_obj_t *parent, TabsOptions options)
{
    return make<Tabs>(parent, std::move(options));
}

// --- Dots ---------------------------------------------------------------------------------------------------------

int dots_height(const Theme &theme)
{
    return theme.metrics.tiny ? 5 : theme.px(26);
}

void paint_dots(Painter &p, Box box, int count, float at, uint32_t behind)
{
    const Theme &t = p.theme;
    const int size = t.metrics.tiny ? 3 : t.px(10), shown = LV_MIN(count, 9);
    const int each = size * 5 / 2, more = t.metrics.tiny ? 4 : t.px(16);        // The one that is on is longer
    const float first = LV_CLAMP(0.0f, at - static_cast<float>(shown - 1) / 2, static_cast<float>(count - shown));
    int left = box.cx() - (each * (shown - 1) + size + more) / 2;
    for (int i = 0; i < shown; i++) {
        const float near = LV_MAX(0.0f, 1 - fabsf(at - first - static_cast<float>(i)));
        const int wide = size + static_cast<int>(lroundf(near * static_cast<float>(more)));
        const uint32_t color = t.skin.one_bit() ? 0xFFFFFF : mix(readable(t.colors().outline, behind, 2), readable(t.colors().primary.color, behind, 3), static_cast<int>(near * 100));
        const Box dot = {left, box.cy() - size / 2, wide, size};
        if (t.skin.one_bit() && near < 0.5f) {
            p.frame(dot, 0, color, LV_MAX(1, t.px(2)));
        } else {
            p.rect(dot, t.control_radius(size), color);
        }
        left += wide + each - size;
    }
}

Dots::Dots(lv_obj_t *parent, int count, int now) : Component(parent, "dots", {}), _count(count), _at(*this, static_cast<float>(now))
{
    set_width(FILL);
}

void Dots::set(int now)
{
    _at.go(static_cast<float>(now), theme().normal());
}

void Dots::set_count(int count)
{
    _count = count;
    invalidate();
}

Extent Dots::measure(int width)
{
    return {width, dots_height(theme())};
}

void Dots::paint(Painter &p)
{
    paint_dots(p, bounds(), _count, _at.now(), behind());
}

Ref<Dots> dots(lv_obj_t *parent, int count, int now)
{
    return make<Dots>(parent, count, now);
}

// --- Carousel -----------------------------------------------------------------------------------------------------

Carousel::Carousel(lv_obj_t *parent, CarouselOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    set_width(_options.width);
    set_touchable(true);
    lv_obj_add_flag(obj(), static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_ONE));
    lv_obj_remove_flag(obj(), LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_scroll_dir(obj(), LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(obj(), LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(obj(), LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(obj(), [](lv_event_t *e) {
        auto *self = static_cast<Carousel *>(lv_event_get_user_data(e));
        const Busy busy(*self);
        self->scrolled();
    }, LV_EVENT_SCROLL_END, this);
}

lv_obj_t *Carousel::add_page(std::string label)
{
    if (!obj()) {
        return nullptr;
    }
    lv_obj_t *page = in_a_column(obj());
    lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    _labels.push_back(std::move(label));
    resize();
    changed();
    return page;
}

Extent Carousel::measure(int width)
{
    if (width == NATURAL) {
        width = theme().metrics.column();
    }
    const int high = _options.height ? _options.height : theme().metrics.tiny ? theme().metrics.height : theme().px(240);
    const uint32_t count = lv_obj_get_child_count(obj());
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *page = lv_obj_get_child(obj(), static_cast<int32_t>(i));
        lv_obj_set_size(page, width, high - dots_height(theme()));
        lv_obj_set_pos(page, static_cast<int32_t>(i) * width, 0);
    }
    return {width, high};
}

void Carousel::show(int page)
{
    page = LV_CLAMP(0, page, static_cast<int>(_labels.size()) - 1);
    if (page == _now || page < 0) {
        return;
    }
    _now = page;
    lv_obj_update_layout(obj());
    lv_obj_scroll_to_x(obj(), page * bounds().w, theme().normal() ? LV_ANIM_ON : LV_ANIM_OFF);
    invalidate();
    changed();
}

void Carousel::scrolled()
{
    const int page = bounds().w ? (lv_obj_get_scroll_x(obj()) + bounds().w / 2) / bounds().w : 0;
    if (page != _now && page >= 0 && page < static_cast<int>(_labels.size())) {
        _now = page;
        changed();
        call(_options.on_change, page);
    }
}

void Carousel::turned(int steps)
{
    const int before = _now;
    show(_now + steps);
    if (_now != before) {
        call(_options.on_change, _now);
    }
}

void Carousel::paint_after(Painter &p)
{
    const int high = dots_height(theme());
    const float at = bounds().w ? static_cast<float>(lv_obj_get_scroll_x(obj())) / static_cast<float>(bounds().w) : 0;
    paint_dots(p, {0, bounds().h - high, bounds().w, high}, static_cast<int>(_labels.size()), at, behind());
}

void Carousel::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    window_of(one, static_cast<int>(_labels.size()), _now, [&](int i) {
        const std::string &label = _labels[static_cast<size_t>(i)];
        return Item{"page-" + std::to_string(i + 1), label, i == _now};
    });
    to.push_back(std::move(one));
}

Result Carousel::perform(const std::string &, const Operation &operation)
{
    const int count = static_cast<int>(_labels.size());
    if (operation.op == Op::Move) {
        turned(operation.delta);
    } else if (operation.op == Op::Focus) {
        if (operation.index < 0 || operation.index >= count) {
            return Result::BadArguments;
        }
        turned(operation.index - _now);
    } else if (operation.op == Op::Select) {
        for (int i = 0; i < count && !operation.option.empty(); i++) {
            if (operation.option == "page-" + std::to_string(i + 1)) {
                turned(i - _now);
                return Result::Done;
            }
        }
        return operation.option.empty() ? Result::Done : Result::UnknownOption;
    } else {
        return Result::Unsupported;
    }
    return Result::Done;
}

Ref<Carousel> carousel(lv_obj_t *parent, CarouselOptions options)
{
    return make<Carousel>(parent, std::move(options));
}

// --- List ---------------------------------------------------------------------------------------------------------

List::List(lv_obj_t *parent, ListOptions options)
    : Component(parent, options.id.empty() ? make_id(options.title) : options.id, options.title), _options(std::move(options)),
      _at(*this, static_cast<float>(LV_MAX(0, _options.focused)))
{
    set_touchable(true);
}

ListItem List::item(int index) const
{
    ListItem one = _options.item ? _options.item(index) : ListItem{};
    if (one.id.empty()) {
        one.id = make_id(one.label);
    }
    if (one.id.empty()) {
        one.id = "item-" + std::to_string(index + 1);
    }
    return one;
}

void List::set_count(int count)
{
    _options.count = count;
    if (_at.target() > static_cast<float>(count - 1)) {
        _at.jump(static_cast<float>(LV_MAX(0, count - 1)));
    }
    invalidate();
    changed();
}

int List::now() const
{
    return LV_CLAMP(0, static_cast<int>(lroundf(_at.target())), LV_MAX(0, _options.count - 1));
}

void List::show(int index)
{
    index = LV_CLAMP(0, index, LV_MAX(0, _options.count - 1));
    if (index != now()) {
        _at.go(static_cast<float>(index), theme().quick() * 3 / 2);
        changed();
    }
}

Extent List::measure(int)
{
    return {theme().metrics.width, theme().metrics.height};
}

int List::pitch() const
{
    const bool tall = !theme().metrics.tiny && _options.count > 0 && !item(0).detail.empty();
    return theme().control(Size::Medium) + (theme().metrics.tiny ? 1 : theme().px(tall ? 24 : 8));
}

void List::paint(Painter &p)
{
    const Theme &t = theme();
    const Metrics &m = t.metrics;
    const Colors &colors = t.colors();
    const int each = pitch(), middle = m.height / 2, column = m.column() + (m.tiny ? 6 : t.px(16));
    const float at = _at.now();
    const uint32_t under = behind();

    // The window. What is in it is what a press picks.
    Look look = control_look(t, t.skin.one_bit() ? Variant::Solid : Variant::Soft, Tone::Primary, 0, under);
    look.deep = false;
    if (t.skin.surface == Surface::Hairline) {
        look.border = static_cast<uint8_t>(t.stroke());
        look.line = colors.primary.color;
    }
    const Box window = {(m.width - column) / 2, middle - (each - t.px(4)) / 2, column, each - t.px(4)};
    if (_options.count > 0) {
        p.box(window, LV_MIN(t.control_radius(window.h), t.px(36)), look);
    }

    const int pad = m.tiny ? 4 : t.px(20);
    const int from = LV_MAX(-1, static_cast<int>(floorf(at - static_cast<float>(middle) / static_cast<float>(each))) - 1);
    const int to = LV_MIN(_options.count - 1, from + m.height / each + 3);
    for (int i = from; i <= to; i++) {
        const float away = static_cast<float>(i) - at;
        const int y = middle + static_cast<int>(lroundf(away * static_cast<float>(each)));
        const int half = t.fonts.text.cap;
        if (y + half < 0 || y - half > m.height) {
            continue;
        }
        const int free = LV_MIN(m.free_width(y - half, y + half) - (m.round ? t.px(30) : 0), column);
        if (free < t.px(90)) {
            continue;
        }
        const Box box = {(m.width - free) / 2, y - each / 2, free, each};
        const int strength = t.skin.one_bit() ? 100 : LV_CLAMP(62, 115 - static_cast<int>(fabsf(away) * static_cast<float>(each) * 100 / static_cast<float>(middle) * 0.7f), 100);
        const auto dim = [&](uint32_t color) { return mix(under, color, strength); };
        if (i < 0) {
            if (!_options.title.empty()) {
                const Face &face = m.tiny ? t.fonts.small : t.fonts.title;
                p.text(face, _options.title, {box.x, box.y - (m.tiny ? 0 : t.px(4)), box.w, box.h}, Align::Center, dim(colors.background.on));
            }
            continue;
        }
        const ListItem one = item(i);
        const bool inside = fabsf(away) < 0.5f;
        const uint32_t ground = inside && look.filled ? look.fill : under;
        const uint32_t ink = one.tone == Tone::Danger ? readable(colors.danger.color, ground) : inside ? (t.skin.one_bit() ? look.ink : readable(colors.background.on, ground)) : colors.background.on;
        int left = box.x + pad, right = box.right() - pad;
        if (one.icon) {
            const int size = t.icon(Size::Medium);
            const uint32_t color = one.tone == Tone::Neutral ? (inside ? colors.primary.color : colors.muted) : t.tone(one.tone).color;
            p.icon(*one.icon, left + size / 2, y, size, t.skin.one_bit() ? ink : dim(readable(color, ground, 3)));
            left += size + words_gap(t);
        }
        if (one.chosen) {
            const int size = t.icon(Size::Small);
            p.icon(icons::check, right - size / 2, y, size, t.skin.one_bit() ? ink : dim(readable(colors.primary.color, ground, 3)), 1.4f);
            right -= size + words_gap(t) / 2;
        }
        const Face &face = body(t);
        if (one.detail.empty() || m.tiny) {
            p.text(face, one.label, {left, box.y, right - left, box.h}, Align::Left, dim(ink));
        } else {
            const int words = face.cap + t.px(12) + t.fonts.small.cap, top = y - words / 2;
            p.text(face, one.label, {left, top, right - left, face.cap}, Align::Left, dim(ink));
            p.text(t.fonts.small, one.detail, {left, top + face.cap + t.px(12), right - left, t.fonts.small.cap}, Align::Left, dim(readable(colors.muted, ground)));
        }
    }
}

bool List::touch(const Touch &touch)
{
    if (_options.count <= 0) {
        return false;
    }
    if (touch.phase == Touch::Down) {
        _at.jump(_at.now());
        _fling.down(_at.now());
    } else if (touch.phase == Touch::Drag) {
        _at.jump(_fling.drag(touch.dy, pitch(), _options.count, false));
        return true;
    } else {
        // Also after a tap, which may have stopped it between two
        _at.go(touch.phase == Touch::Up ? _fling.up(_options.count, false) : roundf(LV_CLAMP(0.0f, _at.now(), static_cast<float>(_options.count - 1))), theme().slow());
        stage()->focus(this, 0, true);
        changed();
    }
    return false;
}

void List::tapped(int, int y)
{
    if (!enabled() || _options.count <= 0) {
        return;
    }
    const int index = static_cast<int>(lroundf(_at.now() + static_cast<float>(y - theme().metrics.height / 2) / static_cast<float>(pitch())));
    if (index >= 0 && index < _options.count) {
        stage()->focus(this, 0, true);
        show(index);
        pick(index);
    }
}

void List::turned(int steps)
{
    show(now() + steps);
}

void List::pick(int index)
{
    call(_options.on_pick, index);
}

bool List::next_part()
{
    if (_options.count > 0) {
        pick(now());
    }
    return true;
}

void List::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    window_of(one, _options.count, now(), [&](int i) {
        const ListItem from = item(i);
        return Item{from.id, from.label, from.chosen};
    });
    to.push_back(std::move(one));
}

Result List::perform(const std::string &, const Operation &operation)
{
    switch (operation.op) {
    case Op::Move:
        turned(operation.delta);
        return Result::Done;
    case Op::Focus:
        if (operation.index < 0 || operation.index >= _options.count) {
            return Result::BadArguments;
        }
        show(operation.index);
        return Result::Done;
    case Op::Select: {
        if (_options.count <= 0) {
            return Result::NoEffect;
        }
        int at = operation.option.empty() ? now() : -1;
        for (int i = 0; i < _options.count && at < 0; i++) {
            at = item(i).id == operation.option ? i : -1;
        }
        if (at < 0) {
            return Result::UnknownOption;
        }
        show(at);
        pick(at);
        return Result::Done;
    }
    default:
        return Result::Unsupported;
    }
}

Ref<List> list(lv_obj_t *parent, ListOptions options)
{
    return make<List>(parent, std::move(options));
}

Ref<List> list(lv_obj_t *parent, std::string title, std::vector<ListItem> items, std::function<void(int)> on_pick)
{
    ListOptions options;
    options.title = std::move(title);
    options.count = static_cast<int>(items.size());
    options.item = [items = std::move(items)](int i) { return items[static_cast<size_t>(i)]; };
    options.on_pick = std::move(on_pick);
    return make<List>(parent, std::move(options));
}

// --- Wheel --------------------------------------------------------------------------------------------------------

int wheel_pitch(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.title.cap + 6 : theme.fonts.title.cap + theme.px(32);
}

void paint_window(Painter &p, Box box, uint32_t behind)
{
    const Theme &t = p.theme;
    if (t.skin.surface == Surface::Flat || t.skin.surface == Surface::Chunky || t.skin.surface == Surface::Glow) {
        p.rect(box, LV_MIN(t.control_radius(box.h), t.px(24)), behind == t.colors().raised.color ? t.colors().surface.color : t.colors().raised.color);
        return;
    }
    const int line = LV_MAX(1, t.metrics.tiny ? 1 : t.stroke());
    p.rect({box.x, box.y, box.w, line}, 0, t.colors().outline);
    p.rect({box.x, box.bottom() - line, box.w, line}, 0, t.colors().outline);
}

void paint_wheel(Painter &p, Box box, float at, int count, bool loops, const std::function<std::string(int)> &item, Align align, uint32_t behind)
{
    const Theme &t = p.theme;
    const int each = wheel_pitch(t), before = p.opa;
    const float half = static_cast<float>(box.h) / 2 / static_cast<float>(each);
    for (int i = static_cast<int>(ceilf(at - half - 0.4f)); static_cast<float>(i) <= at + half + 0.4f; i++) {
        if (!loops && (i < 0 || i >= count)) {
            continue;
        }
        const float away = fabsf(static_cast<float>(i) - at);
        const int y = box.cy() + static_cast<int>(lroundf((static_cast<float>(i) - at) * static_cast<float>(each)));
        if (y - t.fonts.title.cap / 2 < box.y || y + t.fonts.title.cap / 2 > box.bottom()) {
            continue;
        }
        const bool inside = away < 0.5f;
        const bool filled = inside && (t.skin.surface == Surface::Flat || t.skin.surface == Surface::Chunky || t.skin.surface == Surface::Glow);
        const uint32_t ground = filled ? (behind == t.colors().raised.color ? t.colors().surface.color : t.colors().raised.color) : behind;
        p.opa = t.skin.one_bit() ? before : before * LV_CLAMP(35, 100 - static_cast<int>(away / half * 50), 100) / 100;
        p.text(t.fonts.title, item(loops ? around(i, count) : i), {box.x, y - each / 2, box.w, each}, align, inside ? readable(t.colors().background.on, ground) : readable(t.colors().muted, ground));
    }
    p.opa = before;
}

Wheel::Wheel(lv_obj_t *parent, WheelOptions options)
    : Component(parent, options.id, options.label), _options(std::move(options)), _chosen(_options.chosen), _at(*this, static_cast<float>(_options.chosen))
{
    if (!_options.item) {
        _options.count = static_cast<int>(_options.items.size());
    }
    set_width(_options.width);
    set_touchable(true);
}

void Wheel::choose(int index)
{
    if (index >= 0 && index < _options.count && index != _chosen) {
        _chosen = index;
        _at.go(static_cast<float>(index), theme().normal());
        changed();
    }
}

void Wheel::put(float at)
{
    _at.go(at, theme().normal());
    const int index = around(static_cast<int>(lroundf(at)), _options.count);
    if (index != _chosen) {
        _chosen = index;
        changed();
        call(_options.on_change, index);
    }
}

void Wheel::turned(int steps)
{
    if (_options.count > 0) {
        const float to = roundf(_at.target()) + static_cast<float>(steps);
        put(_options.loops ? to : LV_CLAMP(0.0f, to, static_cast<float>(_options.count - 1)));
    }
}

Extent Wheel::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        for (int i = 0; i < LV_MIN(_options.count, 200); i++) {
            width = LV_MAX(width, text_width(t.fonts.title, item(i)));
        }
        width = LV_MIN(width + (t.metrics.tiny ? 8 : t.px(56)), t.metrics.column());
    }
    return {width, _options.rows * wheel_pitch(t)};
}

void Wheel::paint(Painter &p)
{
    const int each = wheel_pitch(theme());
    paint_window(p, {0, (bounds().h - each) / 2, bounds().w, each}, behind());
    if (_options.count > 0) {
        paint_wheel(p, bounds(), _at.now(), _options.count, _options.loops, [&](int i) { return item(i); }, Align::Center, behind());
    }
}

bool Wheel::touch(const Touch &touch)
{
    if (_options.count <= 0) {
        return false;
    }
    if (touch.phase == Touch::Down) {
        _fling.down(_at.now());
    } else if (touch.phase == Touch::Drag && (LV_ABS(touch.dy) >= LV_ABS(touch.dx) || held())) {
        stage()->focus(this, 0, true);
        _at.jump(_fling.drag(touch.dy, wheel_pitch(theme()), _options.count, _options.loops));
        return true;
    } else if (touch.phase == Touch::Up) {
        put(_fling.up(_options.count, _options.loops));
    }
    return false;
}

void Wheel::tapped(int x, int y)
{
    Component::tapped(x, y);
    const int rows = static_cast<int>(lroundf(static_cast<float>(y - bounds().h / 2) / static_cast<float>(wheel_pitch(theme()))));
    if (enabled() && rows) {
        turned(rows);
    }
}

void Wheel::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    window_of(one, _options.count, _chosen, [&](int i) {
        const std::string label = item(i), id = make_id(label);
        return Item{id.empty() ? "item-" + std::to_string(i + 1) : id, label, i == _chosen};
    });
    to.push_back(std::move(one));
}

Result Wheel::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Move) {
        turned(operation.delta);
        return Result::Done;
    }
    if (operation.op == Op::Focus) {
        if (operation.index < 0 || operation.index >= _options.count) {
            return Result::BadArguments;
        }
        put(static_cast<float>(operation.index));
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int i = 0; i < _options.count && !operation.option.empty(); i++) {
        const std::string id = make_id(item(i));
        if ((id.empty() ? "item-" + std::to_string(i + 1) : id) == operation.option) {
            put(static_cast<float>(i));
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;     // What is in the middle is chosen already
}

Ref<Wheel> wheel(lv_obj_t *parent, WheelOptions options)
{
    return make<Wheel>(parent, std::move(options));
}

// --- Opener -------------------------------------------------------------------------------------------------------

Opener::Opener(lv_obj_t *parent, std::string id, std::string label) : Component(parent, std::move(id), std::move(label))
{
    set_touchable(true);
}

void Opener::open()
{
    if (!stage() || count() == 0) {
        return;
    }
    const Ref<Opener> self(this);
    ChooserOptions options;
    options.id = id() + "-options";
    options.owner = id();
    options.radial = _radial;
    options.list.title = label();
    options.list.id = id() + "-options";
    options.list.count = count();
    options.list.focused = LV_MAX(0, chosen_option());
    options.list.item = [self](int i) {
        ListItem one = self ? self->option(i) : ListItem{};
        one.chosen = self && i == self->chosen_option();
        return one;
    };
    options.list.on_pick = [self](int i) {
        if (self) {
            const Busy busy(*self);
            self->picked(i);
        }
    };
    chooser(*stage(), std::move(options));
}

void Opener::describe(std::vector<Affordance> &to) const
{
    Affordance action = about(Kind::Action);
    action.choose_from = id() + "-options";
    if (chosen_option() >= 0) {
        action.label += (action.label.empty() ? "" : ": ") + option(chosen_option()).label;
    }
    to.push_back(std::move(action));
    Affordance options = about(Kind::List);
    options.id = id() + "-options";
    window_of(options, count(), LV_MAX(0, chosen_option()), [&](int i) {
        const ListItem one = option(i);
        return Item{one.id, one.label, i == chosen_option()};
    });
    options.focused = -1;           // Whoever chooses keeps that to themselves
    to.push_back(std::move(options));
}

Result Opener::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    if (operation.option.empty()) {
        open();
        return Result::Done;
    }
    for (int i = 0; i < count(); i++) {
        if (option(i).id == operation.option) {
            picked(i);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

// --- Select -------------------------------------------------------------------------------------------------------

Select::Select(lv_obj_t *parent, SelectOptions options) : Opener(parent, options.id, options.label), _options(std::move(options))
{
    for (Choice &choice : _options.choices) {
        if (choice.id.empty()) {
            choice.id = make_id(choice.label);
        }
    }
    if (_options.chosen >= count()) {
        _options.chosen = -1;
    }
    set_width(_options.width);
}

ListItem Select::option(int index) const
{
    const Choice &choice = _options.choices[static_cast<size_t>(index)];
    return {.id = choice.id, .label = choice.label, .icon = choice.icon};
}

void Select::choose(int index)
{
    if (index >= -1 && index < count() && index != _options.chosen) {
        _options.chosen = index;
        invalidate();
        changed();
    }
}

void Select::picked(int index)
{
    if (index != _options.chosen) {
        choose(index);
        call(_options.on_change, index);
    }
}

Extent Select::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        for (const Choice &choice : _options.choices) {
            width = LV_MAX(width, text_width(body(t), choice.label));
        }
        width = LV_MIN(width + t.icon(Size::Small) + 2 * t.metrics.pad + words_gap(t), t.metrics.column());
    }
    return {width, t.metrics.tiny ? t.control(Size::Medium) : LV_MAX(t.control(Size::Medium), label().empty() ? 0 : t.fonts.small.cap + body(t).cap + t.px(46))};
}

int Select::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

void Select::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    Look look = control_look(t, t.skin.one_bit() || t.skin.surface == Surface::Paper ? Variant::Outline : Variant::Soft, Tone::Neutral, state(), behind());
    look.deep = false;
    p.box(bounds(), stop_radius(0), look);
    const uint32_t ground = look.filled ? look.fill : behind();
    const int pad = t.metrics.tiny ? 4 : t.metrics.pad, size = t.icon(Size::Small);
    p.icon(icons::chevron_down, bounds().w - pad - size / 2, bounds().cy(), size, t.skin.one_bit() ? look.ink : readable(colors.muted, ground, 3));
    int left = pad;
    const int right = bounds().w - pad - size - words_gap(t);
    const bool some = _options.chosen >= 0;
    if (some && _options.choices[static_cast<size_t>(_options.chosen)].icon) {
        const int icon = t.icon(Size::Medium);
        p.icon(*_options.choices[static_cast<size_t>(_options.chosen)].icon, left + icon / 2, bounds().cy(), icon, t.skin.one_bit() ? look.ink : readable(colors.primary.color, ground, 3));
        left += icon + words_gap(t);
    }
    const std::string value = some ? _options.choices[static_cast<size_t>(_options.chosen)].label : _options.hint;
    const uint32_t ink = some ? look.ink : readable(colors.muted, ground);
    if (label().empty() || t.metrics.tiny) {
        p.text(body(t), value, {left, 0, right - left, bounds().h}, Align::Left, ink);
        return;
    }
    const int words = t.fonts.small.cap + t.px(14) + body(t).cap, top = (bounds().h - words) / 2;
    p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {left, top, right - left, t.fonts.small.cap}, Align::Left, t.skin.one_bit() ? look.ink : readable(colors.muted, ground));
    p.text(body(t), value, {left, top + t.fonts.small.cap + t.px(14), right - left, body(t).cap}, Align::Left, ink);
}

Ref<Select> select(lv_obj_t *parent, SelectOptions options)
{
    return make<Select>(parent, std::move(options));
}

// --- Menu ---------------------------------------------------------------------------------------------------------

Menu::Menu(lv_obj_t *parent, MenuOptions options) : Opener(parent, options.id, options.label.empty() ? "More" : options.label), _options(std::move(options))
{
    for (MenuItem &item : _options.items) {
        if (item.id.empty()) {
            item.id = make_id(item.label);
        }
    }
    _radial = _options.radial;
    if (_options.label.empty()) {
        _options.shows_label = false;
    }
}

ListItem Menu::option(int index) const
{
    const MenuItem &item = _options.items[static_cast<size_t>(index)];
    return {.id = item.id, .label = item.label, .icon = item.icon, .tone = item.tone};
}

void Menu::picked(int index)
{
    const auto press = _options.items[static_cast<size_t>(index)].on_press;
    call(press);
}

Extent Menu::measure(int)
{
    const Theme &t = theme();
    const int high = t.control(Size::Medium);
    if (!words()) {
        return {high, high + edge_height(t)};
    }
    const int icon = _options.icon ? t.icon(Size::Small) + words_gap(t) * 2 / 3 : 0;
    return {LV_MIN(text_width(body(t), label()) + icon + t.icon(Size::Small) * 8 / 10 + words_gap(t) * 2 / 3 + high * 3 / 4, t.metrics.column()), high + edge_height(t)};
}

void Menu::paint(Painter &p)
{
    const Theme &t = theme();
    const Look look = control_look(t, _options.variant, Tone::Neutral, state(), behind());
    const Box in = p.box(bounds(), t.control_radius(bounds().h - edge_height(t)), look);
    if (!words()) {
        p.icon(_options.icon ? *_options.icon : icons::more, in.cx(), in.cy(), t.icon(Size::Medium), look.ink);
        return;
    }
    const int size = t.icon(Size::Small), gap = words_gap(t) * 2 / 3, arrow = size * 8 / 10, pad = t.control(Size::Medium) * 3 / 8;
    int left = in.x + pad;
    if (_options.icon) {
        p.icon(*_options.icon, left + size / 2, in.cy(), size, look.ink);
        left += size + gap;
    }
    p.icon(icons::chevron_down, in.right() - pad - arrow / 2, in.cy(), arrow, look.ink);
    p.text(body(t), label(), {left, in.y, in.right() - pad - arrow - gap - left, in.h}, Align::Left, look.ink);
}

Ref<Menu> menu(lv_obj_t *parent, MenuOptions options)
{
    return make<Menu>(parent, std::move(options));
}

// --- Radial -------------------------------------------------------------------------------------------------------

Radial::Radial(lv_obj_t *parent, RadialOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    if (_options.items.size() > 8) {
        _options.items.resize(8);
    }
    for (ListItem &item : _options.items) {
        if (item.id.empty()) {
            item.id = make_id(item.label);
        }
    }
    set_touchable(true);
}

Extent Radial::measure(int)
{
    const int size = _options.size ? _options.size : LV_MIN(theme().metrics.width, theme().metrics.height);
    return {size, size};
}

Box Radial::stop_box(int stop) const
{
    const Theme &t = theme();
    const int count = LV_MAX(1, stops()), side = bounds().w;
    const int size = t.metrics.tiny ? t.control(Size::Small) : t.control(count > 6 ? Size::Medium : Size::Large) * LV_MIN(100, side * 100 / t.px(400)) / 100;
    const int radius = side / 2 - size / 2 - (t.metrics.tiny ? 1 : _options.size ? focus_reach(t) : t.px(34));
    const float angle = 360.0f * static_cast<float>(stop) / static_cast<float>(count);
    return {circle_x(side / 2, static_cast<float>(radius), angle) - size / 2, circle_y(side / 2, static_cast<float>(radius), angle) - size / 2, size, size};
}

int Radial::stop_radius(int stop) const
{
    return theme().control_radius(stop_box(stop).h);
}

void Radial::paint(Painter &p)
{
    const Theme &t = theme();
    int now = focused_stop();
    if (state() & PRESSED) {
        now = pressed_stop();
    }
    for (int i = 0; i < stops(); i++) {
        const ListItem &item = _options.items[static_cast<size_t>(i)];
        const Box box = stop_box(i);
        const bool lit = i == now || item.chosen;
        Look look = control_look(t, lit ? Variant::Solid : t.skin.one_bit() ? Variant::Outline : Variant::Soft, lit ? Tone::Primary : item.tone, 0, behind());
        look.deep = look.shines = false;
        p.box(box, stop_radius(i), look);
        if (item.icon) {
            p.icon(*item.icon, box.cx(), box.cy(), box.h * 48 / 100, look.ink);
        } else {
            p.text(t.fonts.small, initials(item.label), box, Align::Center, look.ink);
        }
    }
    const int middle = bounds().w / 2, room = bounds().w - 2 * (stop_box(0).h + (t.metrics.tiny ? 3 : t.px(56)));
    const bool some = now >= 0 && now < stops();
    const std::string &words = some ? _options.items[static_cast<size_t>(now)].label : label();
    const Face &face = !t.metrics.tiny && text_width(t.fonts.title, words) <= room ? t.fonts.title : body(t);
    const auto lines = wrap_text(face, words, room, 2);
    const int high = (static_cast<int>(lines.size()) - 1) * face.line + face.cap;
    p.lines(face, lines, {middle - room / 2, middle - high / 2, room, high + face.cap}, Align::Center, some ? t.colors().background.on : readable(t.colors().muted, behind()));
}

void Radial::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    window_of(one, stops(), LV_MAX(0, focused_stop()), [&](int i) {
        const ListItem &item = _options.items[static_cast<size_t>(i)];
        return Item{item.id, item.label, item.chosen};
    });
    to.push_back(std::move(one));
}

Result Radial::perform(const std::string &, const Operation &operation)
{
    const int count = stops(), now = LV_MAX(0, focused_stop());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = operation.op == Op::Focus ? operation.index : LV_CLAMP(0, now + operation.delta, count - 1);
        if (to < 0 || to >= count) {
            return Result::BadArguments;
        }
        stage()->turn_to(this, to);
        changed();
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int i = 0; i < count; i++) {
        if (operation.option.empty() ? i == now : _options.items[static_cast<size_t>(i)].id == operation.option) {
            activate(i);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

Ref<Radial> radial(lv_obj_t *parent, RadialOptions options)
{
    return make<Radial>(parent, std::move(options));
}

// --- Accordion ----------------------------------------------------------------------------------------------------

Accordion::Accordion(lv_obj_t *parent, AccordionOptions options)
    : Toggling(parent, std::move(options.id), std::move(options.label), options.open, std::move(options.on_change)), _icon(options.icon),
      _text(std::move(options.text)), _alone(options.alone)
{
    set_width(FILL);
}

static int accordion_head(const Theme &theme)
{
    return theme.control(Size::Medium) + (theme.metrics.tiny ? 0 : theme.px(4));
}

lv_obj_t *Accordion::content()
{
    if (!_content && obj()) {
        _content = in_a_column(obj());
        lv_obj_add_event_cb(_content, [](lv_event_t *e) { static_cast<Accordion *>(lv_event_get_user_data(e))->resize(); }, LV_EVENT_SIZE_CHANGED, this);
        resize();
    }
    return _content;
}

Box Accordion::stop_box(int) const
{
    return {0, 0, bounds().w, accordion_head(theme())};
}

int Accordion::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(accordion_head(theme())), theme().card_radius());
}

void Accordion::activate(int)
{
    lv_obj_t *parent = lv_obj_get_parent(obj());
    for (uint32_t i = 0; !on() && _alone && i < lv_obj_get_child_count(parent); i++) {
        Component *one = Component::of(lv_obj_get_child(parent, static_cast<int32_t>(i)));
        if (one && one != this && one->part() == Part::Accordion && static_cast<Accordion *>(one)->_alone) {
            static_cast<Accordion *>(one)->set_on(false);
        }
    }
    flip();
}

void Accordion::tapped(int x, int y)
{
    if (stop_box(0).contains(x, y)) {
        Component::tapped(x, y);
    } else {
        stage()->tapped_beside();
    }
}

void Accordion::animated(const Tween &)
{
    resize();       // The arrow turns, and what is below moves at once
}

Extent Accordion::measure(int width)
{
    const Theme &t = theme();
    const int head = accordion_head(t), pad = t.metrics.tiny ? 2 : t.px(18);
    _lines.clear();
    if (_content) {
        if (lv_obj_has_flag(_content, LV_OBJ_FLAG_HIDDEN) == on()) {
            lv_obj_set_flag(_content, LV_OBJ_FLAG_HIDDEN, !on());
            changed();
        }
        lv_obj_set_width(_content, width - 2 * pad);
        lv_obj_set_pos(_content, pad, head);
        lv_obj_update_layout(_content);
        return {width, head + (on() ? lv_obj_get_height(_content) + pad : 0)};
    }
    if (!on() || _text.empty()) {
        return {width, head};
    }
    _lines = wrap_text(t.fonts.small, _text, width - 2 * pad, 100);
    return {width, head + static_cast<int>(_lines.size()) * t.fonts.small.line + (t.metrics.tiny ? 0 : t.px(14))};
}

void Accordion::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const uint32_t under = behind();
    const int head = accordion_head(t), pad = t.metrics.tiny ? 2 : t.px(18), size = t.icon(Size::Small);
    if (state() & PRESSED) {
        p.rect(stop_box(0), stop_radius(0), mix(under, colors.background.on, 8));
    }
    int left = pad;
    if (_icon) {
        const int icon = t.icon(Size::Medium);
        p.icon(*_icon, left + icon / 2, head / 2, icon, readable(on() ? colors.primary.color : colors.muted, under, 3));
        left += icon + words_gap(t);
    }
    p.text(body(t), label(), {left, 0, bounds().w - left - pad - size - words_gap(t), head}, Align::Left, colors.background.on);
    // An arrow that turns over
    const int cx = bounds().w - pad - size / 2, half = size * 30 / 100, rise = static_cast<int>(lroundf(static_cast<float>(size) * 0.15f * (1 - 2 * LV_CLAMP(0.0f, sway(), 1.0f))));
    const uint32_t color = readable(colors.muted, under, 3);
    const int stroke = t.metrics.tiny ? 1 : LV_MAX(2, t.stroke());
    p.line(cx - half, head / 2 - rise, cx, head / 2 + rise, stroke, color);
    p.line(cx, head / 2 + rise, cx + half, head / 2 - rise, stroke, color);
    p.lines(t.fonts.small, _lines, {pad, head, bounds().w - 2 * pad, bounds().h}, Align::Left, readable(colors.muted, under));
    if (!t.metrics.tiny && focused_stop() < 0) {
        p.rect({0, bounds().h - 1, bounds().w, 1}, 0, mix(under, colors.outline, t.skin.one_bit() ? 100 : 60));
    }
}

Ref<Accordion> accordion(lv_obj_t *parent, AccordionOptions options)
{
    return make<Accordion>(parent, std::move(options));
}

} // namespace kit
