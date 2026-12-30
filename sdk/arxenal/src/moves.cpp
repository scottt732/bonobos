#include "../moves.hpp"
#include "../parts.hpp"
#include "../series.hpp"
#include "../sizes.hpp"
#include "../units.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

// --- Pad ----------------------------------------------------------------------------------------------------------

Pad::Pad(lv_obj_t *parent, PadOptions options) : Component(parent, id_or(options.id, options.label, "pad"), options.label), _options(std::move(options))
{
    _ways[0] = Travel(_options.min_x, _options.max_x, _options.step), _ways[1] = Travel(_options.min_y, _options.max_y, _options.step);
    _options.step = _ways[0].step();
    _options.min_x = _ways[0].min(), _options.max_x = _ways[0].max(), _options.min_y = _ways[1].min(), _options.max_y = _ways[1].max();
    _options.x = within(_options.min_x, _options.x, _options.max_x, _options.min_x), _options.y = within(_options.min_y, _options.y, _options.max_y, _options.min_y);
    set_width(_options.width);
    set_touchable(true);
}

void Pad::set(float x, float y)
{
    // What a finger has goes by the finger
    const bool has_x = waits(0, [this, x] { set(x, _options.y); }), has_y = waits(1, [this, y] { set(_options.x, y); });
    place(has_x ? _options.x : x, has_y ? _options.y : y);
}

void Pad::parts_changed()
{
    if (held() && !can(_second)) {
        if (has_finger(!_second) && can(!_second)) {
            _second = !_second;                         // It goes on with the other way
        } else {
            stage()->let_go();
        }
    }
}

void Pad::place(float x, float y)
{
    _options.x = within(_options.min_x, x, _options.max_x, _options.x);         // What isn't a number changes nothing
    _options.y = within(_options.min_y, y, _options.max_y, _options.y);
    invalidate();
    changed();
}

bool Pad::put(float x, float y)
{
    x = within(_options.min_x, x, _options.max_x, _options.x), y = within(_options.min_y, y, _options.max_y, _options.y);
    if (x == _options.x && y == _options.y) {
        return false;
    }
    if (x != _options.x) {
        outdated(0);
    }
    if (y != _options.y) {
        outdated(1);
    }
    place(x, y);
    call(_options.on_change, _options.x, _options.y);
    return true;
}

// From between two steps the first one goes to the nearest on that side, as everywhere
bool Pad::nudged(int x, int y)
{
    const auto from = [](const Travel &way, float value, int steps) {
        const float near = way.fit(value);
        return !steps ? value : (steps > 0 && near > value) || (steps < 0 && near < value) ? way.moved(near, steps + (steps > 0 ? -1 : 1)) : way.moved(near, steps);
    };
    return put(from(_ways[0], _options.x, can(false) ? x : 0), from(_ways[1], _options.y, can(true) ? y : 0));
}

bool Pad::next_part()
{
    if (!_second && can(true)) {
        _second = true;
        return true;
    }
    return false;
}

int Pad::head() const
{
    return sizes::HEAD.of(theme());
}

Extent Pad::measure(int width)
{
    const Theme &t = theme();
    const int size = _options.size ? _options.size : sizes::PAD.of(t);
    width = width == NATURAL ? LV_MIN(size, t.metrics.column()) : width;
    return {width, head() + LV_MIN(size, width)};
}

Box Pad::stop_box(int) const
{
    const int size = bounds().h - head(), wide = theme().metrics.tiny ? bounds().w - 2 : size;
    return {(bounds().w - wide) / 2, head(), wide, size};
}

lv_point_t Pad::puck() const
{
    const Box in = stop_box(0).inset(theme().metrics.tiny ? 5 : theme().px(20));
    return {in.x + to_whole(series::share_of(_options.x, _options.min_x, _options.max_x) * static_cast<float>(in.w)), in.bottom() - to_whole(series::share_of(_options.y, _options.min_y, _options.max_y) * static_cast<float>(in.h))};
}

void Pad::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Box box = stop_box(0);
    const uint32_t ink = readable(colors.background.on, behind()), strong = bit ? 0xFFFFFF : readable(colors.primary.color, behind(), 3);
    const std::string words = joined({number_text(_options.x, _options.step, _options.unit), number_text(_options.y, _options.step, _options.unit)});
    const int wide = LV_MIN(text_width(t.body(), words) + 1, bounds().w * 7 / 10);
    p.text(t.body(), words, {bounds().w - wide, 0, wide, head()}, Align::Right, held() ? readable(colors.primary.color, behind()) : ink);
    p.text(t.body(), label(), {0, 0, bounds().w - wide - t.metrics.gap, head()}, Align::Left, ink);
    Look look = control_look(t, bit ? Variant::Outline : Variant::Soft, Tone::Neutral, static_cast<uint8_t>(state() & DISABLED), behind());
    look.deep = false;
    p.box(box, stop_radius(0), look);
    const uint32_t ground = look.filled ? look.fill : behind(), line = bit ? 0xFFFFFF : readable(colors.outline, ground, 1.5f);
    const int inset = tiny ? 5 : t.px(20), thick = LV_MAX(1, tiny ? 1 : t.px(2));
    const Box in = box.inset(inset);
    const int x = puck().x, y = puck().y;
    if (!tiny) {
        p.rect({in.x, box.cy(), in.w, 1}, 0, line), p.rect({box.cx(), in.y, 1, in.h}, 0, line);
    }
    // A line through the point along what the dial moves: across for x, upright for y
    const uint32_t now = held() ? bit ? 0xFFFFFF : colors.focus : line;
    if (!held() || !_second) {
        const Box way = {box.x + thick, y - thick / 2, box.w - 2 * thick, held() ? 2 * thick : thick};
        paint_part(p, can(false), way, [&] { p.rect(way, 0, now); });
    }
    if (!held() || _second) {
        const Box way = {x - thick / 2, box.y + thick, held() ? 2 * thick : thick, box.h - 2 * thick};
        paint_part(p, can(true), way, [&] { p.rect(way, 0, now); });
    }
    p.disc(x, y, tiny ? 4 : t.metrics.thumb / 2 + t.px(3), bit ? 0 : ground);
    const int radius = tiny ? 3 : t.metrics.thumb / 2;
    paint_part(p, can_use(0), {x - radius, y - radius, 2 * radius + 1, 2 * radius + 1}, [&] { p.disc(x, y, radius, strong); });
}

// Around the line that it goes along: across for x, upright for y
std::optional<Component::PartMark> Pad::part_mark(const std::string &part) const
{
    if (part != "x" && part != "y") {
        return {};
    }
    const Box box = stop_box(0);
    const lv_point_t at = puck();
    return line_mark(theme(), box, at.x, at.y, part == "y");
}

void Pad::go_to(int x, int y)
{
    const Box in = stop_box(0).inset(theme().metrics.tiny ? 5 : theme().px(20));
    const float right = LV_CLAMP(0.0f, static_cast<float>(x - in.x) / static_cast<float>(LV_MAX(1, in.w)), 1.0f), up = LV_CLAMP(0.0f, static_cast<float>(in.bottom() - y) / static_cast<float>(LV_MAX(1, in.h)), 1.0f);
    for (const bool second : {false, true}) {
        if (can(second)) {
            finger_has(second);
        }
    }
    put(can(false) ? _ways[0].under(right) : _options.x, can(true) ? _ways[1].under(up) : _options.y);
}

bool Pad::touch(const Touch &touch)
{
    if (touch.phase == Touch::Drag && (taken_before() || stop_box(0).contains(touch.x - touch.dx, touch.y - touch.dy))) {
        if (take_dial(0, true)) {
            go_to(touch.x, touch.y);
        }
        return true;
    }
    return false;
}

void Pad::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    if (!stop_box(0).contains(x, y)) {
        stage()->tapped_beside();
        return;
    }
    if (take_dial(0, true)) {
        go_to(x, y);
    }
}

void Pad::describe(std::vector<Affordance> &to) const
{
    for (const bool second : {false, true}) {
        Affordance one = about(Kind::Range);
        const std::string part = heard_name(second ? "y" : "x", word(second ? "part_y" : "part_x"));
        one.id += second ? "-y" : "-x";
        one.label = one.label.empty() ? part : word("label_and_part", {{"label", one.label}, {"part", part}});
        one.value = second ? _options.y : _options.x;
        one.min = second ? _options.min_y : _options.min_x;
        one.max = second ? _options.max_y : _options.max_x;
        one.step = _options.step;
        one.unit = _options.unit;
        say_off(one, second ? "y" : "x");
        to.push_back(std::move(one));
    }
}

Result Pad::perform(const std::string &which, const Operation &operation)
{
    const bool second = which == id() + "-y";
    if (operation.op == Op::Nudge) {
        return nudged(second ? 0 : static_cast<int>(operation.delta), second ? static_cast<int>(operation.delta) : 0) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    const float value = _ways[second].fit(operation.value);
    put(second ? _options.x : value, second ? value : _options.y);         // The one that nobody touched stays as the app gave it
    return Result::Done;
}

Ref<Pad> pad(lv_obj_t *parent, PadOptions options)
{
    return make_with<Pad>(parent, std::move(options));
}

// --- ReorderList --------------------------------------------------------------------------------------------------

ReorderList::ReorderList(lv_obj_t *parent, ReorderListOptions options) : Component(parent, id_or(options.id, options.label, "order"), options.label), _options(std::move(options))
{
    give_ids(_options.items);
    set_width(_options.width);
    set_touchable(true);
}

std::vector<std::string> ReorderList::order() const
{
    std::vector<std::string> all;
    for (const Choice &one : _options.items) {
        all.push_back(one.id);
    }
    return all;
}

void ReorderList::set_items(std::vector<Choice> items)
{
    if (waits(0, [this, items] { set_items(items); })) {
        return;                                 // The order is one thing, and a finger is changing it
    }
    give_ids(items);
    const std::vector<Choice> before = std::exchange(_options.items, std::move(items));
    _dragged = _dragged < 0 ? -1 : same_in(_options.items, before, _dragged);
    resize();
    stage()->rearranged(*this, [&](int stop) { return same_in(_options.items, before, stop); });
}

bool ReorderList::move(int from, int to)
{
    const int count = stops();
    to = LV_CLAMP(0, to, count - 1);
    if (from < 0 || from >= count || from == to) {
        return false;
    }
    const std::vector<Choice> before = _options.items;
    const auto first = _options.items.begin();
    from < to ? std::rotate(first + from, first + from + 1, first + to + 1) : std::rotate(first + to, first + from, first + from + 1);
    invalidate();
    stage()->rearranged(*this, [&](int stop) { return same_in(_options.items, before, stop); });
    outdated();
    call(_options.on_change, order());
    return true;
}

void ReorderList::turned(int steps)
{
    const int at = stage()->focused_stop();
    move(at, at + LV_CLAMP(-stops(), steps, stops()));
}

int ReorderList::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

int ReorderList::pitch() const
{
    return sizes::ORDER_ROW.of(theme());
}

Box ReorderList::stop_box(int stop) const
{
    return {0, head() + stop * pitch(), bounds().w, pitch()};
}

int ReorderList::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(pitch()), theme().px(16));
}

Extent ReorderList::measure(int width)
{
    return {width == NATURAL ? theme().metrics.column() : width, head() + LV_MAX(1, stops()) * pitch()};
}

void ReorderList::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const uint32_t ink = readable(colors.background.on, behind()), muted = readable(colors.muted, behind(), 3);
    const int pad = tiny ? 1 : t.px(10), size = t.icon(Size::Small), up = held() ? stage()->focused_stop() : _dragged;
    p.text(t.body(), label(), {0, 0, bounds().w, head()}, Align::Left, ink);
    if (_options.items.empty()) {
        p.text(t.fonts.small, word("none"), {pad, head(), bounds().w - 2 * pad, pitch()}, Align::Left, readable(colors.muted, behind()));
    }
    for (int i = 0; i < stops(); i++) {
        const Choice &one = _options.items[static_cast<size_t>(i)];
        const Box box = stop_box(i);
        if (i && !tiny) {
            p.rect({box.x + pad, box.y, box.w - 2 * pad, 1}, 0, dividing_line(t, behind()));
        }
        if (i == up || (pressed_stop() == i && (state() & PRESSED))) {      // The one that somebody has taken
            t.skin.one_bit() ? p.frame(box, 0, 0xFFFFFF, 1) : p.rect(box, stop_radius(i), row_pressed(t, behind()));
        }
        int left = box.x + pad;
        if (one.icon) {
            p.icon(*one.icon, left + size / 2, box.cy(), size, readable(i == up ? colors.primary.color : colors.muted, behind(), 3));
            left += size + (tiny ? 3 : t.px(14));
        }
        const int grip = tiny ? 7 : t.px(24);
        p.text(t.body(), one.label, {left, box.y, box.right() - pad - grip - left - pad, box.h}, Align::Left, ink);
        for (const int line : {-1, 0, 1}) {                     // Where it is dragged by, though it can be anywhere
            p.rect({box.right() - pad - grip, box.cy() + line * (tiny ? 2 : t.px(7)), grip, tiny ? 1 : LV_MAX(1, t.px(2))}, 0, i == up ? readable(colors.primary.color, behind(), 3) : muted);
        }
    }
}

bool ReorderList::touch(const Touch &touch)
{
    const int grip = theme().metrics.tiny ? 20 : theme().px(70);
    if (touch.phase == Touch::Drag) {
        if (_dragged < 0) {
            const int from = (touch.y - touch.dy - head()) / pitch();
            // Only by its handle, as a drag elsewhere is for the page
            if (touch.x - touch.dx < bounds().w - grip || touch.y - touch.dy < head() || from >= stops()) {
                return false;
            }
            _dragged = from;
            if (!take_dial(from)) {
                _dragged = -1;
                return true;
            }
        }
        const int to = LV_CLAMP(0, (touch.y - head()) / pitch(), stops() - 1);
        finger_has();
        if (to != _dragged) {
            const int before = std::exchange(_dragged, to);
            move(before, to);
        }
        return true;
    }
    if (touch.phase == Touch::Up || touch.phase == Touch::Cancel) {
        _dragged = -1;
        invalidate();
    }
    return false;
}

void ReorderList::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    for (const Choice &item : _options.items) {
        one.items.push_back({item.id, item.label, false});
    }
    one.total = stops();
    one.focused = focused_stop();
    const std::string name = one.label;
    to.push_back(std::move(one));
    if (stops() > 1) {
        for (const bool down : {false, true}) {
            Affordance move = about(Kind::Action);
            move.id += down ? "-down" : "-up";
            move.label = name.empty() ? word(down ? "part_down" : "part_up") : word("label_and_part", {{"label", name}, {"part", word(down ? "part_down" : "part_up")}});
            move.choose_from = id();
            move.changed = false;
            move.now.clear();
            to.push_back(std::move(move));
        }
    }
}

Result ReorderList::perform(const std::string &which, const Operation &operation)
{
    const int count = stops(), now = focused_stop();
    if (which == id()) {
        if (operation.op != Op::Move && operation.op != Op::Focus) {
            return Result::Unsupported;                 // Selecting one does nothing here: nobody could say what it should do
        }
        const int to = count ? moved_by(now, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        stage()->turn_to(this, to);
        changed();
        return Result::Done;
    }
    if (operation.op == Op::Focus) {
        return Result::Done;
    }
    if (operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    if (operation.option.empty()) {
        return Result::BadArguments;
    }
    for (int i = 0; i < count; i++) {
        if (_options.items[static_cast<size_t>(i)].id == operation.option) {
            return move(i, i + (which == id() + "-down" ? 1 : -1)) ? Result::Done : Result::NoEffect;
        }
    }
    return Result::UnknownOption;
}

Ref<ReorderList> reorder_list(lv_obj_t *parent, ReorderListOptions options)
{
    return make_with<ReorderList>(parent, std::move(options));
}

// --- Pager --------------------------------------------------------------------------------------------------------

Pager::Pager(lv_obj_t *parent, PagerOptions options) : Component(parent, id_or(options.id, options.label, "pager"), options.label), _options(std::move(options))
{
    _options.count = LV_MAX(0, _options.count);
    _options.page = LV_CLAMP(0, _options.page, LV_MAX(0, _options.count - 1));
    set_width(_options.width);
    set_touchable(true);
}

void Pager::set(int page, int count)
{
    _options.count = LV_MAX(0, count);
    _options.page = LV_CLAMP(0, page, LV_MAX(0, _options.count - 1));
    invalidate();
    changed();
}

bool Pager::put(int page)
{
    page = LV_CLAMP(0, page, LV_MAX(0, _options.count - 1));
    if (page == _options.page) {
        return false;
    }
    set(page, _options.count);
    call(_options.on_change, page);
    return true;
}

Extent Pager::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? LV_MIN(t.metrics.column(), 2 * t.control(Size::Medium) + (t.metrics.tiny ? 60 : t.px(150))) : width, t.control(Size::Medium)};
}

void Pager::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int high = bounds().h;
    const uint32_t ink = readable(colors.background.on, behind());
    for (const bool later : {false, true}) {
        const bool possible = later ? _options.page + 1 < _options.count : _options.page > 0;
        p.icon(later ? icons::chevron_right : icons::chevron_left, later ? bounds().w - high / 2 : high / 2, high / 2, t.icon(Size::Medium), possible ? readable(t.skin.one_bit() ? 0xFFFFFF : colors.primary.color, behind(), 3) : no_further(ink, t, behind()), 1.2f);
    }
    p.text(t.body(), _options.count ? word("digits_of", {{"n", std::to_string(_options.page + 1)}, {"all", std::to_string(_options.count)}}) : word("none"), {high, 0, bounds().w - 2 * high, high}, Align::Center, held() ? readable(colors.primary.color, behind()) : ink);
}

void Pager::tapped(int x, int)
{
    if (!enabled() || !stops()) {
        return;
    }
    if (take_dial(0, true) && (x < bounds().w / 3 || x >= bounds().w * 2 / 3)) {
        put(_options.page + (x < bounds().w / 2 ? -1 : 1));
    }
}

void Pager::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        Affordance one = about(Kind::Range);
        one.label = one.label.empty() ? word("page") : one.label;
        one.value = static_cast<float>(_options.page + 1);
        one.min = 1;
        one.max = static_cast<float>(_options.count);
        to.push_back(std::move(one));
    }
}

Result Pager::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Nudge) {
        return put(_options.page + LV_CLAMP(-_options.count, static_cast<int>(operation.delta), _options.count)) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    put(to_whole(LV_CLAMP(0.0f, static_cast<float>(operation.value), static_cast<float>(_options.count))) - 1);
    return Result::Done;
}

Ref<Pager> pager(lv_obj_t *parent, PagerOptions options)
{
    return make_with<Pager>(parent, std::move(options));
}

// --- BottomBar ----------------------------------------------------------------------------------------------------

BottomBar::BottomBar(lv_obj_t *parent, BottomBarOptions options) : Choosing(parent, id_or(options.id, options.label, "bottom-bar"), options.label, std::move(options.choices), options.chosen, std::move(options.on_change))
{
    set_width(options.width);
}

Extent BottomBar::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, sizes::BOTTOM_BAR.of(t)};
}

static Box bar_box(Box all, int count, int stop)
{
    count = LV_MAX(1, count);
    const int left = all.w * stop / count;
    return {left, 0, all.w * (stop + 1) / count - left, all.h};
}

// What is drawn in a part of it, for the words
static int bar_room(const Theme &theme, int wide) { return theme.metrics.tiny ? wide : wide - 4; }

bool BottomBar::fits(const BottomBarOptions &options, const Theme &theme, int width)
{
    const int count = static_cast<int>(options.choices.size());
    for (int i = 0; i < count; i++) {
        const Choice &one = options.choices[static_cast<size_t>(i)];
        const Box box = bar_box({0, 0, width > 0 ? width : theme.metrics.column(), 0}, count, i);
        if (!(theme.metrics.tiny && one.icon) && text_width(theme.fonts.small, one.label) > LV_MAX(0, bar_room(theme, box.w))) {
            return false;
        }
    }
    return true;
}

Box BottomBar::stop_box(int stop) const { return bar_box(bounds(), Choosing::stops(), stop); }

void BottomBar::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Face &small = t.fonts.small;
    p.rect({0, 0, bounds().w, LV_MAX(1, tiny ? 1 : t.px(2))}, 0, dividing_line(t, behind()));
    for (int i = 0; i < Choosing::stops(); i++) {
        const Choice &one = choices()[static_cast<size_t>(i)];
        const Box box = stop_box(i);
        const bool on = i == chosen(), pressed = pressed_stop() == i && (state() & PRESSED);
        const uint32_t color = readable(on ? bit ? 0xFFFFFF : colors.primary.color : pressed ? colors.background.on : colors.muted, behind());
        if (tiny) {                                     // One line has room for one of them
            one.icon ? p.icon(*one.icon, box.cx(), box.cy() + 1, 9, color) : p.text(small, one.label, box, Align::Center, color);
        } else {
            const int size = one.icon ? t.icon(Size::Medium) : 0, gap = one.icon && !one.label.empty() ? t.px(8) : 0, top = (box.h - size - gap - (one.label.empty() ? 0 : small.cap)) / 2;
            if (one.icon) {
                p.icon(*one.icon, box.cx(), top + size / 2, size, color, on ? 1.4f : 1);
            }
            p.text(small, one.label, {box.x + 2, top + size + gap, bar_room(t, box.w), small.cap}, Align::Center, color);
        }
        if (on) {                                       // Not by its colour alone
            const int wide = tiny ? box.w - 4 : box.w * 4 / 10, line = tiny ? 1 : t.px(4);
            p.rect({box.cx() - wide / 2, 0, wide, tiny ? 2 : line}, tiny ? 0 : line / 2, color);
        }
    }
}

Ref<BottomBar> bottom_bar(lv_obj_t *parent, BottomBarOptions options)
{
    return make_with<BottomBar>(parent, std::move(options));
}

// --- Drawer -------------------------------------------------------------------------------------------------------

namespace {

// The places in it, below each other
class Places final : public Choosing {
public:
    Places(lv_obj_t *parent, std::string id, std::string title, std::vector<Choice> choices, int chosen, std::function<void(int)> on_change)
        : Choosing(parent, std::move(id), std::move(title), std::move(choices), chosen, std::move(on_change))
    {
        set_width(FILL);
    }
    Box stop_box(int stop) const override { return {0, head() + stop * pitch(), bounds().w, pitch()}; }
    void stop_reached(int stop) override            // What scrolls is around it
    {
        const Box box = stop_box(stop);
        lv_obj_t *around = lv_obj_get_parent(obj());
        lv_obj_update_layout(around);
        const int high = lv_obj_get_content_height(around), top = lv_obj_get_scroll_y(around);
        if (box.y < top || box.bottom() > top + high) {
            lv_obj_scroll_to_y(around, box.y < top ? LV_MAX(0, box.y - pitch()) : box.bottom() - high, theme().normal() ? LV_ANIM_ON : LV_ANIM_OFF);
        }
    }

protected:
    int head() const { return label().empty() ? 0 : theme().fonts.title.cap + (theme().metrics.tiny ? 4 : theme().px(36)); }
    int pitch() const { return sizes::DRAWER_ROW.of(theme()); }
    int stop_radius(int) const override { return LV_MIN(theme().control_radius(pitch()), theme().px(20)); }
    Extent measure(int width) override { return {width == NATURAL ? theme().metrics.column() : width, head() + LV_MAX(1, Choosing::stops()) * pitch()}; }
    void paint(Painter &p) override
    {
        const Theme &t = theme();
        const Colors &colors = t.colors();
        const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
        const int pad = tiny ? 2 : t.px(16), size = t.icon(Size::Small);
        p.text(t.fonts.title, label(), {pad, 0, bounds().w - 2 * pad, t.fonts.title.cap + 2}, Align::Left, readable(colors.background.on, behind()));
        for (int i = 0; i < Choosing::stops(); i++) {
            const Choice &one = choices()[static_cast<size_t>(i)];
            const Box box = stop_box(i).inset(0, tiny ? 0 : t.px(3));
            const bool on = i == chosen();
            uint32_t ground = behind();
            if (on || (pressed_stop() == i && (state() & PRESSED))) {
                Look look = control_look(t, bit ? Variant::Outline : Variant::Soft, on ? Tone::Primary : Tone::Neutral, 0, behind());
                look.deep = look.shines = false;
                p.box(box, stop_radius(i), look);
                ground = look.filled ? look.fill : ground;
            }
            const uint32_t ink = readable(on && !bit ? colors.primary.color : colors.background.on, ground);
            int left = pad;
            if (one.icon) {
                p.icon(*one.icon, left + size / 2, box.cy(), size, ink);
                left += size + (tiny ? 3 : t.px(16));
            }
            p.text(t.body(), one.label, {left, box.y, box.w - left - pad, box.h}, Align::Left, ink);
        }
    }
};

} // namespace

Drawer::Drawer(lv_obj_t *, Stage &stage, DrawerOptions options) : Overlay(stage, options.id, {}, true)
{
    const Theme &t = theme();
    const Metrics &m = t.metrics;
    const bool all = m.round || m.tiny;
    name(options.title);
    _opaque = all;
    _panel_obj = plain(obj());
    lv_obj_add_flag(_panel_obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_remove_flag(_panel_obj, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(_panel_obj, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(_panel_obj, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_size(_panel_obj, all ? m.width : LV_MIN(m.width * 80 / 100, t.px(400)), m.height);
    // On a round one the first and the last have to come to where it is wide enough
    const int sides = m.round ? (m.width - m.column()) / 2 : m.tiny ? 4 : t.px(20), ends = m.round ? m.height * 22 / 100 : m.tiny ? 4 : t.px(28);
    lv_obj_set_style_pad_hor(_panel_obj, sides, LV_PART_MAIN);
    lv_obj_set_style_pad_top(_panel_obj, ends + m.inset_top, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(_panel_obj, ends + m.inset_bottom, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_panel_obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_panel_obj, lv_color_hex(t.colors().background.color), LV_PART_MAIN);
    const auto places = make<Places>(_panel_obj, options.id + "-list", options.title, std::move(options.choices), options.chosen, [this, told = std::move(options.on_change)](int index) {
        close();                                        // First, so that what is told can open something else
        if (told) {
            told(index);
        }
    });
    _sideways = true;
    place(_panel_obj, options.side == DrawerSide::Left ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, 0);
    if (places->Choosing::stops()) {
        stage.focus(places.get(), LV_MAX(0, places->chosen()));
        places->stop_reached(LV_MAX(0, places->chosen()));
    }
}

void Drawer::restyled()
{
    if (!_panel_obj) {
        return;
    }
    lv_obj_set_style_bg_color(_panel_obj, lv_color_hex(theme().colors().background.color), LV_PART_MAIN);
}

Ref<Drawer> drawer(Stage &stage, DrawerOptions options)
{
    auto closed = std::move(options.on_closed);
    const Ref<Drawer> one = make<Drawer>(stage.root(), stage, std::move(options));
    one->on_closed(std::move(closed));
    stage.changed();                                    // What it covers lets go
    return one;
}

} // namespace arx
