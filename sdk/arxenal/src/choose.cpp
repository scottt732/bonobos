#include "../choose.hpp"
#include "../overlay.hpp"

#include <cmath>

namespace arx {

int around(int index, int count)
{
    return count <= 0 ? 0 : (index % count + count) % count;
}

// The items an affordance has room for
static void window_of(Affordance &one, int count, int now, const std::function<Item(int)> &item)
{
    const bool all = one.sets && count <= MOST_CHOICES;         // Of a choice others have all, or it is none
    const int from = all ? 0 : LV_MAX(0, now - 50), to = all ? count : LV_MIN(count, from + 101);
    for (int i = from; i < to; i++) {
        one.items.push_back(item(i));
    }
    one.items_start = from;
    one.focused = count ? now : -1;
    one.total = count;
}

// --- Dragged ------------------------------------------------------------------------------------------------------

float Dragged::to(int delta, int pitch, int count, bool loops) const
{
    const float at = _start - static_cast<float>(delta) / static_cast<float>(LV_MAX(1, pitch)), end = static_cast<float>(count - 1);
    return loops ? at : at < 0 ? at * 0.35f : at > end ? end + (at - end) * 0.35f : at;     // Beyond the end it only gives a little
}

float nearest_row(float at, int count, bool loops)
{
    return loops ? roundf(at) : LV_CLAMP(0.0f, roundf(at), static_cast<float>(LV_MAX(0, count - 1)));
}

float nearest_turn(float at, int index, int count)
{
    const auto all = static_cast<float>(LV_MAX(1, count));
    return static_cast<float>(index) + all * roundf((at - static_cast<float>(index)) / all);
}

// --- Tabs ---------------------------------------------------------------------------------------------------------

Tabs::Tabs(lv_obj_t *parent, TabsOptions options)
    : Choosing(parent, std::move(options.id), std::move(options.label), std::move(options.choices), options.chosen, std::move(options.on_change)),
      _at(*this, static_cast<float>(LV_MAX(0, options.chosen))), _scroll(*this, 0)
{
    set_width(options.width);
}

static int tab_width(const Theme &t, const Choice &choice)
{
    const int words = choice.label.empty() ? 0 : text_width(t.body(), choice.label);
    return words + (choice.icon ? t.icon(Size::Small) + (words ? t.words_gap() / 2 : 0) : 0) + 2 * (t.metrics.tiny ? 3 : t.px(16));
}

bool Tabs::fits(const TabsOptions &options, const Theme &theme, int width)
{
    int all = 0;
    for (const Choice &one : options.choices) {
        all += tab_width(theme, one);
    }
    return all <= (width > 0 ? width : theme.metrics.column());
}

Extent Tabs::measure(int width)
{
    const Theme &t = theme();
    const int high = t.control(Size::Medium);
    _whole = 0;
    _parts.clear();
    for (const Choice &choice : choices()) {
        _parts.push_back({_whole, 0, tab_width(t, choice), high});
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
    const float most = static_cast<float>(LV_MAX(0, _whole - have));      // Without any tabs they take less than there is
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
    box.x -= to_whole(_scroll.now());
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
    const int scrolled = to_whole(_scroll.now()), high = bounds().h, line = t.metrics.tiny ? 1 : LV_MAX(3, t.px(5));
    const int pad = t.metrics.tiny ? 3 : t.px(16);
    p.rect({0, high - LV_MAX(1, t.px(2)), bounds().w, LV_MAX(1, t.px(2))}, 0, dividing_line(t, behind()));
    // The line under it goes from one tab to the next, as wide as the words over it
    const float at = LV_CLAMP(0.0f, _at.now(), static_cast<float>(_parts.size() - 1));
    const Box &a = _parts[static_cast<size_t>(at)], &b = _parts[LV_MIN(_parts.size() - 1, static_cast<size_t>(at) + 1)];
    const float part = at - floorf(at);
    const int left = a.x + static_cast<int>(static_cast<float>(b.x - a.x) * part) + pad / 2, wide = a.w + static_cast<int>(static_cast<float>(b.w - a.w) * part) - pad;
    const uint32_t primary = readable(colors.primary.color, behind(), 3);
    if (chosen() >= 0) {
        if (const Shine shine = tab_shine(t.skin); shine.percent) {
            const int more = t.px(static_cast<float>(shine.height));
            p.rect({left - scrolled, high - line - more, wide, line + more}, 0, primary, shine.percent);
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
        const int words = choice.label.empty() ? 0 : text_width(t.body(), choice.label), size = t.icon(Size::Small);
        const int icon = choice.icon ? size + (words ? t.words_gap() / 2 : 0) : 0;
        const int start = box.x + (box.w - words - icon) / 2;
        if (choice.icon) {
            p.icon(*choice.icon, start + size / 2, box.cy(), size, color);
        }
        p.text(t.body(), choice.label, {start + icon, 0, words + 1, high - line}, Align::Left, color);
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
    return make_with<Tabs>(parent, std::move(options));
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
        const int wide = size + to_whole(near * static_cast<float>(more));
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
    _ids.push_back(make_id(label));
    _ids.back() = _ids.back().empty() ? "page-" + std::to_string(_ids.size()) : _ids.back();
    _labels.push_back(std::move(label));
    give_ids(_ids, _labels);
    resize();
    const int last = static_cast<int>(_labels.size()) - 1;
    if (_options.chosen >= last && last > 0 && _now == last - 1) {      // On its way there, page by page: beyond the last one it is that
        _now = last;                        // Without moving there, and only this once
        _options.chosen = last == _options.chosen ? 0 : _options.chosen;
        lv_obj_update_layout(obj());
        lv_obj_scroll_to_x(obj(), _now * bounds().w, LV_ANIM_OFF);
    }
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
    _options.chosen = 0;
    page = LV_CLAMP(0, page, static_cast<int>(_labels.size()) - 1);
    if (page == _now || page < 0) {
        return;
    }
    _now = page;
    lv_obj_update_layout(obj());
    _showing = true;                    // It may still have been on its way, and where that ends isn't where somebody went
    lv_obj_scroll_to_x(obj(), page * bounds().w, theme().normal() ? LV_ANIM_ON : LV_ANIM_OFF);
    _showing = false;
    invalidate();
    changed();
}

void Carousel::scrolled()
{
    if (_showing) {
        return;
    }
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
        return Item{_ids[static_cast<size_t>(i)], label, i == _now};
    });
    to.push_back(std::move(one));
}

Result Carousel::perform(const std::string &, const Operation &operation)
{
    const int count = static_cast<int>(_labels.size());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = count ? moved_by(_now, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        turned(to - _now);
    } else if (operation.op == Op::Select) {
        for (int i = 0; i < count && !operation.option.empty(); i++) {
            if (operation.option == _ids[static_cast<size_t>(i)]) {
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
    return make_with<Carousel>(parent, std::move(options));
}

// --- List ---------------------------------------------------------------------------------------------------------

List::List(lv_obj_t *parent, ListOptions options)
    : Component(parent, options.id.empty() ? make_id(options.title) : options.id, options.title), _options(std::move(options)),
      _at(*this, static_cast<float>(LV_MAX(0, _options.focused))), _told(now())
{
    set_touchable(true);
    if (count() > 0) {
        _row = now();
        _row_id = row_id(_row);
    }
}

ListItem List::item(int index) const
{
    return item_of(own(index));
}

ListItem List::item_of(int index) const
{
    return _options.item ? _options.item(index) : ListItem{};
}

static std::string base_of(const ListItem &one)
{
    return one.id.empty() ? make_id(one.label) : one.id;
}

static constexpr int MANY = 101;        // As many as are sent at once

// Of a long list whose items have ids, the app knows that they differ
void List::read_names() const
{
    if (!_names.known()) {
        const bool given = _options.count > MANY && !item_of(0).id.empty();
        _names.read(given ? 0 : _options.count, [this](int i) { return base_of(item_of(i)); });
    }
}

void List::set_count(int count)
{
    _options.count = count;
    sift(true);
}

void List::show_only(std::function<bool(const ListItem &)> fits)
{
    _fits = std::move(fits);
    sift(false);
}

void List::sift(bool changed_items)
{
    _shown.clear();
    _names.forget();
    for (int i = 0; i < _options.count && _fits; i++) {
        if (_fits(item_of(i))) {
            _shown.push_back(i);
        }
    }
    stay(changed_items);
    _told = now();
    invalidate();
    changed();
}

// Its id, with a number only if that doesn't mean asking for thousands
std::string List::row_id(int own) const
{
    if (!_names.known() && _options.count <= MANY) {
        read_names();
    }
    const std::string base = base_of(item_of(own));
    return _names.known() ? _names.name(own, base) : base;
}

void List::stay(bool changed_items)
{
    const int before = now();
    int to = -1;
    for (int away = 0; away < count() && to < 0 && !_row_id.empty(); away++) {      // From where it was, outwards
        for (const int at : {before - away, before + away}) {
            if (to < 0 && at >= 0 && at < count() && row_id(own(at)) == _row_id) {
                to = at;
            }
        }
    }
    const bool gone = to < 0 && _row >= 0;
    to = to < 0 ? LV_CLAMP(0, to_whole(_at.target()), LV_MAX(0, count() - 1)) : to;
    if (to != to_whole(_at.target())) {
        _at.jump(LV_CLAMP(0.0f, _at.now() + static_cast<float>(to) - _at.target(), static_cast<float>(LV_MAX(0, count() - 1))));     // Nothing on the screen moves
        _at.go(static_cast<float>(to), 0);
    }
    if (count() > 0 && (!gone || changed_items)) {
        _row = own(to);
        _row_id = row_id(_row);
    }
    if (gone && changed_items) {
        stage()->renew(*this);
    }
}

int List::now() const
{
    return LV_CLAMP(0, to_whole(_at.target()), LV_MAX(0, count() - 1));
}

void List::show(int index)
{
    index = LV_CLAMP(0, index, LV_MAX(0, count() - 1));
    _told = index;
    arrived(index);
    if (index != now()) {
        _at.go(static_cast<float>(index), theme().quick() * 3 / 2);
        changed();
    }
}

void List::arrived(int index)
{
    if (count() > 0 && own(index) != _row) {
        _row = own(index);
        _row_id = row_id(_row);
    }
}

void List::tell_focus()
{
    arrived(now());
    if (now() != _told && count() > 0) {
        _told = now();
        call(_options.on_focus, own(_told));
    }
}

Extent List::measure(int)
{
    return {theme().metrics.width, theme().metrics.height};
}

int List::pitch() const
{
    const bool tall = !theme().metrics.tiny && count() > 0 && !item(0).detail.empty();
    return theme().control(Size::Medium) + (theme().metrics.tiny ? 1 : theme().px(tall ? 24 : 8));
}

void List::paint(Painter &p)
{
    const Theme &t = theme();
    const Metrics &m = t.metrics;
    const Colors &colors = t.colors();
    const int each = pitch(), middle = m.height / 2, column = m.column() + (m.tiny ? 6 : t.px(16));
    const float at = count() > 0 ? _at.now() : 0;       // One without items may wait for the one that it is to be on
    const uint32_t under = behind();

    // The window. What is in it is what a press picks.
    const Look look = list_window_look(t, under);
    const Box window = {(m.width - column) / 2, middle - (each - t.px(4)) / 2, column, each - t.px(4)};
    if (count() > 0) {
        p.box(window, LV_MIN(t.control_radius(window.h), t.px(36)), look);
        if (focused_stop() >= 0 && !held()) {       // The dial would take hold of it. Held, the window itself is the mark
            p.focus(window, LV_MIN(t.control_radius(window.h), t.px(36)), false);
        }
    }

    const int pad = m.tiny ? 4 : t.px(20);
    const int from = LV_MAX(-1, static_cast<int>(floorf(at - static_cast<float>(middle) / static_cast<float>(each))) - 1);
    const int to = LV_MIN(count() - 1, from + m.height / each + 3);
    for (int i = from; i <= to; i++) {
        const float away = static_cast<float>(i) - at;
        const int y = middle + to_whole(away * static_cast<float>(each));
        const int half = t.fonts.text.cap;
        if (y + half < 0 || y - half > m.height) {
            continue;
        }
        const int free = LV_MIN(m.free_width(y - half, y + half) - (m.round ? t.px(30) : 0), column);
        if (free < t.px(90)) {
            continue;
        }
        const Box box = {(m.width - free) / 2, y - each / 2, free, each};
        const int strength = list_strength(t, fabsf(away) * static_cast<float>(each) / static_cast<float>(middle));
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
        const RowColors row = list_colors(t, under, inside);
        const uint32_t ink = one.tone == Tone::Danger ? row.danger : row.text;
        int left = box.x + pad, right = box.right() - pad;
        if (one.icon) {
            const int size = t.icon(Size::Medium);
            p.icon(*one.icon, left + size / 2, y, size, dim(list_icon(t, one.tone, under, inside)));
            left += size + t.words_gap();
        }
        if (one.chosen) {
            const int size = t.icon(Size::Small);
            p.icon(icons::check, right - size / 2, y, size, dim(row.mark), 1.4f);
            right -= size + t.words_gap() / 2;
        }
        const Face &face = t.body();
        if (one.detail.empty() || m.tiny) {
            p.text(face, one.label, {left, box.y, right - left, box.h}, Align::Left, dim(ink));
        } else {
            const int words = face.cap + t.px(12) + t.fonts.small.cap, top = y - words / 2;
            p.text(face, one.label, {left, top, right - left, face.cap}, Align::Left, dim(ink));
            p.text(t.fonts.small, one.detail, {left, top + face.cap + t.px(12), right - left, t.fonts.small.cap}, Align::Left, dim(row.detail));
        }
    }
}

bool List::touch(const Touch &touch)
{
    if (count() <= 0) {
        return false;
    }
    if (touch.phase == Touch::Down) {
        _at.jump(_at.now());
        _drag.down(_at.now());
    } else if (touch.phase == Touch::Drag) {
        _at.jump(_drag.to(touch.dy, pitch(), count(), false));
        return true;
    } else {
        // Also after a tap, which may have stopped it between two. What was interrupted goes back to where it was
        const bool counts = stage()->usable(*this);
        _at.go(nearest_row(counts ? _at.now() : static_cast<float>(_told), count(), false), theme().slow());
        changed();
        if (counts && take_dial(0, true)) {
            tell_focus();
        }
    }
    return false;
}

void List::tapped(int, int y)
{
    if (!enabled() || count() <= 0) {
        return;
    }
    const int index = to_whole(_at.now() + static_cast<float>(y - theme().metrics.height / 2) / static_cast<float>(pitch()));
    if (index >= 0 && index < count()) {
        if (take_dial(0, true) && index < count()) {
            show(index);
            pick(index);
        }
    }
}

void List::turned(int steps)
{
    const int before = now();
    show(LV_CLAMP(0, before + LV_CLAMP(-count(), steps, count()), LV_MAX(0, count() - 1)));
    _told = before;
    tell_focus();
}

void List::pick(int index)
{
    call(_options.on_pick, own(index));
}

bool List::next_part()
{
    if (count() > 0) {
        pick(now());
    }
    return true;
}

void List::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    read_names();
    window_of(one, count(), now(), [&](int i) {
        const ListItem from = item(i);
        return Item{_names.name(own(i), base_of(from)), from.label, from.chosen};
    });
    to.push_back(std::move(one));
}

Result List::perform(const std::string &, const Operation &operation)
{
    switch (operation.op) {
    case Op::Move:
    case Op::Focus: {
        const int to = count() > 0 ? moved_by(now(), operation, count()) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        turned(to - now());
        return Result::Done;
    }
    case Op::Select: {
        if (count() <= 0) {
            return Result::NoEffect;
        }
        int at = operation.option.empty() ? now() : -1;
        read_names();
        for (int i = 0; i < count() && at < 0; i++) {
            at = _names.name(own(i), base_of(item(i))) == operation.option ? i : -1;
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
    return make_with<List>(parent, std::move(options));
}

Ref<List> list(lv_obj_t *parent, std::string title, std::vector<ListItem> items, std::function<void(int)> on_pick)
{
    ListOptions options;
    options.title = std::move(title);
    options.count = static_cast<int>(items.size());
    options.item = [items = std::move(items)](int i) { return items[static_cast<size_t>(i)]; };
    options.on_pick = std::move(on_pick);
    return make_with<List>(parent, std::move(options));
}

// --- Wheel --------------------------------------------------------------------------------------------------------

int wheel_pitch(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.title.cap + 6 : theme.fonts.title.cap + theme.px(32);
}

void paint_window(Painter &p, Box box, uint32_t behind)
{
    const Theme &t = p.theme;
    const Look look = wheel_window_look(t, behind);
    if (look.filled) {
        p.rect(box, LV_MIN(t.control_radius(box.h), t.px(24)), look.fill);
        return;
    }
    const int line = LV_MAX(1, look.border);
    p.rect({box.x, box.y, box.w, line}, 0, look.line);
    p.rect({box.x, box.bottom() - line, box.w, line}, 0, look.line);
}

void paint_wheel(Painter &p, Box box, float at, int count, bool loops, const std::function<std::string(int)> &item, Align align, uint32_t behind)
{
    const Theme &t = p.theme;
    const int each = wheel_pitch(t);
    const float half = static_cast<float>(box.h) / 2 / static_cast<float>(each);
    for (int i = static_cast<int>(ceilf(at - half - 0.4f)); static_cast<float>(i) <= at + half + 0.4f; i++) {
        if (!loops && (i < 0 || i >= count)) {
            continue;
        }
        const float away = fabsf(static_cast<float>(i) - at);
        const int y = box.cy() + to_whole((static_cast<float>(i) - at) * static_cast<float>(each));
        if (y - t.fonts.title.cap / 2 < box.y || y + t.fonts.title.cap / 2 > box.bottom()) {
            continue;
        }
        const uint32_t color = away < 0.5f ? wheel_window_look(t, behind).ink : wheel_row(t, behind, away / half);
        p.text(t.fonts.title, item(loops ? around(i, count) : i), {box.x, y - each / 2, box.w, each}, align, color);
    }
}

Wheel::Wheel(lv_obj_t *parent, WheelOptions options)
    : Component(parent, options.id, options.label), _options(std::move(options)), _chosen(0), _at(*this, 0)
{
    if (!_options.item) {
        _options.count = static_cast<int>(_options.items.size());
    }
    _chosen = LV_CLAMP(0, _options.chosen, LV_MAX(0, _options.count - 1));
    _waits = _options.count > 0 ? -1 : _options.chosen;
    _at.jump(static_cast<float>(_chosen));
    set_width(_options.width);
    set_touchable(true);
    arrived();
}

void Wheel::arrived()
{
    if (_options.count > 0) {       // With a number only if that doesn't mean asking for thousands
        _chosen_id = _names.known() || _options.count <= MANY ? id_of(_chosen) : base(_chosen);
    }
}

void Wheel::set_items(std::vector<std::string> items, std::vector<std::string> ids)
{
    _options.items = std::move(items);
    _options.ids = std::move(ids);
    _options.item = nullptr;
    set_count(static_cast<int>(_options.items.size()));
}

void Wheel::set_count(int count)
{
    _options.count = LV_MAX(0, count);
    _names.forget();
    const int before = _chosen;
    int to = -1;
    if (_waits >= 0 && _options.count > 0) {
        to = LV_MIN(_waits, _options.count - 1);
        _waits = -1;
    }
    const bool numbered = _options.count <= MANY;
    for (int away = 0; away < LV_MAX(before + 1, _options.count) && to < 0 && !_chosen_id.empty(); away++) {      // From where it was, outwards
        for (const int at : {before - away, before + away}) {
            if (to < 0 && at >= 0 && at < _options.count && (numbered ? id_of(at) : base(at)) == _chosen_id) {
                to = at;
            }
        }
    }
    const bool gone = to < 0 && _options.count > 0 && !_chosen_id.empty();
    _chosen = to < 0 ? LV_CLAMP(0, before, LV_MAX(0, _options.count - 1)) : to;
    _at.jump(static_cast<float>(_chosen));
    arrived();
    resize();
    changed();
    if (gone) {
        stage()->renew(*this);
    }
}

void Wheel::choose(int index)
{
    if (waits(0, [this, index] { choose(index); })) {
        return;
    }
    _waits = _options.count > 0 ? -1 : index;
    index = LV_CLAMP(0, index, LV_MAX(0, _options.count - 1));
    if (index != _chosen) {
        _chosen = index;
        arrived();
        _at.go(static_cast<float>(index), theme().normal());
        changed();
    }
}

void Wheel::put(float at)
{
    _at.go(at, theme().normal());
    const int index = around(to_whole(at), _options.count);
    if (index != _chosen) {
        _chosen = index;
        arrived();
        changed();
        outdated();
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

bool Wheel::fits(const WheelOptions &options, const Theme &theme, int width)
{
    const int count = options.item ? options.count : static_cast<int>(options.items.size());
    for (int i = 0; i < LV_MIN(count, 200); i++) {
        if (text_width(theme.fonts.title, options.item ? options.item(i) : options.items[static_cast<size_t>(i)]) > (width > 0 ? width : theme.metrics.column())) {
            return false;
        }
    }
    return true;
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
        _drag.down(_at.now());
    } else if (touch.phase == Touch::Drag && (LV_ABS(touch.dy) >= LV_ABS(touch.dx) || taken_before())) {
        if (take_dial(0, true)) {
            finger_has();
            _at.jump(_drag.to(touch.dy, wheel_pitch(theme()), _options.count, _options.loops));
        }
        return true;
    } else if (touch.phase == Touch::Up) {
        put(nearest_row(_at.now(), _options.count, _options.loops));
    } else if (touch.phase == Touch::Cancel) {          // Something came between: it is what it was
        _at.go(_options.loops ? nearest_turn(_at.now(), _chosen, _options.count) : static_cast<float>(_chosen), theme().normal());
    }
    return false;
}

void Wheel::tapped(int x, int y)
{
    Component::tapped(x, y);
    const int rows = to_whole(static_cast<float>(y - bounds().h / 2) / static_cast<float>(wheel_pitch(theme())));
    if (has_dial() && rows) {
        turned(rows);
    }
}

void Wheel::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    one.sets = true;
    window_of(one, _options.count, _chosen, [&](int i) {
        return Item{id_of(i), item(i), i == _chosen};
    });
    for (int i = 0; i < _options.count && !_options.reset_to.empty(); i++) {
        one.standard_item = id_of(i) == _options.reset_to ? _options.reset_to : one.standard_item;
    }
    to.push_back(std::move(one));
}

void Wheel::reset()
{
    for (int i = 0; i < _options.count && !_options.reset_to.empty(); i++) {
        if (id_of(i) == _options.reset_to) {
            put(static_cast<float>(i));
            return;
        }
    }
}

std::string Wheel::base(int index) const
{
    return static_cast<size_t>(index) < _options.ids.size() ? _options.ids[static_cast<size_t>(index)] : make_id(item(index));
}

std::string Wheel::id_of(int index) const
{
    if (!_names.known()) {
        _names.read(_options.count, [this](int i) { return base(i); });
    }
    return _names.name(index, base(index));
}

Result Wheel::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Move && _options.count > 0) {
        turned(_options.loops ? operation.delta % _options.count : moved_by(_chosen, operation, _options.count) - _chosen);
        return Result::Done;
    }
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = operation.op == Op::Focus ? moved_by(_chosen, operation, _options.count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        put(static_cast<float>(to));
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (_options.count <= 0) {
        return Result::NoEffect;
    }
    for (int i = 0; i < _options.count && !operation.option.empty(); i++) {
        if (id_of(i) == operation.option) {
            put(static_cast<float>(i));
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;     // What is in the middle is chosen already
}

Ref<Wheel> wheel(lv_obj_t *parent, WheelOptions options)
{
    return make_with<Wheel>(parent, std::move(options));
}

// --- Opener -------------------------------------------------------------------------------------------------------

Opener::Opener(lv_obj_t *parent, std::string id, std::string label) : Component(parent, std::move(id), std::move(label))
{
    set_touchable(true);
}

void Opener::open()
{
    if (!obj() || count() == 0 || (_open && _open->is_open())) {
        return;                     // Nobody needs it twice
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
    options.list.item = [self](int i) { return self ? self->marked(i) : ListItem{}; };
    options.list.on_pick = [self](int i) {
        if (self && self->can_be_used()) {
            const Busy busy(*self);
            self->picked(i);
        }
    };
    const Busy busy(*this);
    _open = chooser(*stage(), std::move(options));
    if (_open && obj()) {               // What it covers has let go, which may have taken either away
        _open->opened_by(*this);
        opened(*_open);
    }
}

ListItem Opener::marked(int index) const
{
    ListItem one = index < count() ? option(index) : ListItem{};
    one.chosen = index == chosen_option();
    return one;
}

void Opener::options_changed()
{
    if (!_open) {
        return;
    }
    if (count() == 0) {
        _open->close();
    } else if (_open->list()) {
        _open->list()->set_count(count());
    } else if (_open->ring()) {
        std::vector<ListItem> items;
        for (int i = 0; i < count(); i++) {
            items.push_back(marked(i));
        }
        _open->ring()->set_items(std::move(items));
    }
}

void Opener::describe(std::vector<Affordance> &to) const
{
    Affordance action = about(Kind::Action);
    action.label = _to_others.empty() ? action.label : _to_others;
    action.choose_from = id() + "-options";
    if (chosen_option() >= 0) {
        const std::string now = option(chosen_option()).label;
        action.label = action.label.empty() ? now : word("label_and_value", {{"label", action.label}, {"value", now}});
    }
    to.push_back(std::move(action));
    Affordance options = about(Kind::List);
    options.id = id() + "-options";
    options.label = _to_others.empty() ? options.label : _to_others;
    options.changed = false;                    // The action says so
    options.now.clear();
    window_of(options, count(), LV_MAX(0, chosen_option()), [&](int i) {
        const ListItem one = option(i);
        return Item{one.id, one.label, i == chosen_option()};
    });
    options.focused = -1;           // Whoever chooses keeps that to themselves
    to.push_back(std::move(options));
}

Result Opener::perform(const std::string &which, const Operation &operation)
{
    if (operation.op != Op::Invoke || which != id()) {          // The list only says what there is to choose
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
    give_ids(_options.choices);
    if (_options.chosen >= count()) {
        _waits = count() ? -1 : _options.chosen;
        _options.chosen = -1;
    }
    set_width(_options.width);
}

void Select::set_choices(std::vector<Choice> choices)
{
    give_ids(choices);
    const std::vector<Choice> before = std::exchange(_options.choices, std::move(choices));
    const int waits = _options.choices.empty() ? _waits : std::exchange(_waits, -1);
    _options.chosen = before.empty() && waits >= 0 ? (waits < count() ? waits : -1) : same_in(_options.choices, before, _options.chosen);
    resize();
    changed();
    options_changed();
}

ListItem Select::option(int index) const
{
    const Choice &choice = _options.choices[static_cast<size_t>(index)];
    return {.id = choice.id, .label = choice.label, .icon = choice.icon};
}

void Select::choose(int index)
{
    const int to = index >= 0 && index < count() ? index : -1;
    _waits = count() ? -1 : index;
    if (to != _options.chosen) {
        _options.chosen = to;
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
            width = LV_MAX(width, text_width(t.body(), choice.label));
        }
        width = LV_MIN(width + t.icon(Size::Small) + 2 * t.metrics.pad + t.words_gap(), t.metrics.column());
    }
    return {width, t.metrics.tiny ? t.control(Size::Medium) : LV_MAX(t.control(Size::Medium), label().empty() ? 0 : t.fonts.small.cap + t.body().cap + t.px(46))};
}

int Select::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

void paint_opener(Painter &p, Box box, int radius, const std::string &label, const std::string &value, bool some, const Icon *picture, const Icon &mark, uint8_t state, uint32_t behind)
{
    const Theme &t = p.theme;
    const Colors &colors = t.colors();
    Look look = control_look(t, t.skin.one_bit() || t.skin.surface == Surface::Paper ? Variant::Outline : Variant::Soft, Tone::Neutral, state, behind);
    look.deep = false;
    p.box(box, radius, look);
    const uint32_t ground = look.filled ? look.fill : behind;
    const int pad = t.metrics.tiny ? 4 : t.metrics.pad, size = t.icon(Size::Small);
    p.icon(mark, box.right() - pad - size / 2, box.cy(), size, t.skin.one_bit() ? look.ink : readable(colors.muted, ground, 3));
    int left = box.x + pad;
    const int right = box.right() - pad - size - t.words_gap();
    if (picture) {
        const int icon = t.icon(Size::Medium);
        p.icon(*picture, left + icon / 2, box.cy(), icon, t.skin.one_bit() ? look.ink : readable(colors.primary.color, ground, 3));
        left += icon + t.words_gap();
    }
    const uint32_t ink = some ? look.ink : readable(colors.muted, ground);
    if (label.empty() || t.metrics.tiny) {
        p.text(t.body(), value, {left, box.y, right - left, box.h}, Align::Left, ink);
        return;
    }
    const int words = t.fonts.small.cap + t.px(14) + t.body().cap, top = box.y + (box.h - words) / 2;
    p.text(t.fonts.small, t.skin.capitals ? capitals(label) : label, {left, top, right - left, t.fonts.small.cap}, Align::Left, t.skin.one_bit() ? look.ink : readable(colors.muted, ground));
    p.text(t.body(), value, {left, top + t.fonts.small.cap + t.px(14), right - left, t.body().cap}, Align::Left, ink);
}

void Select::paint(Painter &p)
{
    const bool some = _options.chosen >= 0;
    const std::string value = some ? _options.choices[static_cast<size_t>(_options.chosen)].label : _options.hint == SelectOptions().hint ? word("choose") : _options.hint;
    paint_opener(p, bounds(), stop_radius(0), label(), value, some, some ? _options.choices[static_cast<size_t>(_options.chosen)].icon : nullptr, icons::chevron_down, state(), behind());
}

Ref<Select> select(lv_obj_t *parent, SelectOptions options)
{
    return make_with<Select>(parent, std::move(options));
}

// --- Menu ---------------------------------------------------------------------------------------------------------

Menu::Menu(lv_obj_t *parent, MenuOptions options)
    : Opener(parent, options.id.empty() && options.label.empty() ? "more" : options.id, options.label.empty() ? word("more") : options.label), _options(std::move(options))
{
    give_ids(_options.items);
    _radial = _options.radial;
}

void Menu::relabeled()
{
    _options.label = label();
    if (_options.label.empty()) {
        name(word("more"));             // As one that is made without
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
    const int icon = _options.icon ? t.icon(Size::Small) + t.words_gap() * 2 / 3 : 0;
    return {LV_MIN(text_width(t.body(), label()) + icon + t.icon(Size::Small) * 8 / 10 + t.words_gap() * 2 / 3 + high * 3 / 4, t.metrics.column()), high + edge_height(t)};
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
    const int size = t.icon(Size::Small), gap = t.words_gap() * 2 / 3, arrow = size * 8 / 10, pad = t.control(Size::Medium) * 3 / 8;
    int left = in.x + pad;
    if (_options.icon) {
        p.icon(*_options.icon, left + size / 2, in.cy(), size, look.ink);
        left += size + gap;
    }
    p.icon(icons::chevron_down, in.right() - pad - arrow / 2, in.cy(), arrow, look.ink);
    p.text(t.body(), label(), {left, in.y, in.right() - pad - arrow - gap - left, in.h}, Align::Left, look.ink);
}

Ref<Menu> menu(lv_obj_t *parent, MenuOptions options)
{
    return make_with<Menu>(parent, std::move(options));
}

// --- Radial -------------------------------------------------------------------------------------------------------

Radial::Radial(lv_obj_t *parent, RadialOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    trim();
    set_touchable(true);
    let_through(_options.lets_through);
}

void Radial::trim()
{
    if (_options.items.size() > static_cast<size_t>(MOST)) {
        _options.items.resize(static_cast<size_t>(MOST));
    }
    give_ids(_options.items);
}

void Radial::set_items(std::vector<ListItem> items)
{
    const std::vector<ListItem> before = std::exchange(_options.items, std::move(items));
    trim();
    stage()->rearranged(*this, [&](int stop) { return same_in(_options.items, before, stop); });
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
    const int radius = side / 2 - size / 2 - (t.metrics.tiny ? 1 : _options.size ? focus_reach(t) : LV_MAX(t.px(34), t.metrics.inset_top));
    const float angle = 360.0f * static_cast<float>(stop) / static_cast<float>(count);
    return {circle_x(side / 2, static_cast<float>(radius), angle) - size / 2, circle_y(side / 2, static_cast<float>(radius), angle) - size / 2, size, size};
}

bool Radial::is_drawn(int x, int y) const
{
    for (int i = 0; i < stops(); i++) {
        if (stop_box(i).contains(x, y)) {
            return true;
        }
    }
    return false;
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
    const Face &face = !t.metrics.tiny && text_width(t.fonts.title, words) <= room ? t.fonts.title : t.body();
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
    if (count == 0 && (operation.op == Op::Move || operation.op == Op::Select)) {
        return Result::NoEffect;            // There is nothing to go to and nothing to pick, as in an empty list or wheel
    }
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = moved_by(now, operation, count);
        if (to < 0) {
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
    return make_with<Radial>(parent, std::move(options));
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
        p.rect(stop_box(0), stop_radius(0), lightly_pressed(t, under));
    }
    int left = pad;
    if (_icon) {
        const int icon = t.icon(Size::Medium);
        p.icon(*_icon, left + icon / 2, head / 2, icon, readable(on() ? colors.primary.color : colors.muted, under, 3));
        left += icon + t.words_gap();
    }
    p.text(t.body(), label(), {left, 0, bounds().w - left - pad - size - t.words_gap(), head}, Align::Left, colors.background.on);
    // An arrow that turns over
    const int cx = bounds().w - pad - size / 2, half = size * 30 / 100, rise = to_whole(static_cast<float>(size) * 0.15f * (1 - 2 * LV_CLAMP(0.0f, sway(), 1.0f)));
    const uint32_t color = readable(colors.muted, under, 3);
    const int stroke = t.metrics.tiny ? 1 : LV_MAX(2, t.stroke());
    p.line(cx - half, head / 2 - rise, cx, head / 2 + rise, stroke, color);
    p.line(cx, head / 2 + rise, cx + half, head / 2 - rise, stroke, color);
    p.lines(t.fonts.small, _lines, {pad, head, bounds().w - 2 * pad, bounds().h}, Align::Left, readable(colors.muted, under));
    if (!t.metrics.tiny && focused_stop() < 0) {
        p.rect({0, bounds().h - 1, bounds().w, 1}, 0, dividing_line(t, under));
    }
}

Ref<Accordion> accordion(lv_obj_t *parent, AccordionOptions options)
{
    return make_with<Accordion>(parent, std::move(options));
}

} // namespace arx
