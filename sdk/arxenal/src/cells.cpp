#include "../cells.hpp"
#include "../sizes.hpp"
#include "../units.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

// --- Celled -------------------------------------------------------------------------------------------------------

Celled::Celled(lv_obj_t *parent, std::string id, std::string label, Amounts amounts, Tone tone) : Component(parent, std::move(id), std::move(label)), _amounts(std::move(amounts)), _tone(tone)
{
    _amounts.step = _amounts.step > 0 && _amounts.step <= 1 ? _amounts.step : 0.05f;
    _amounts.ending = _amounts.ending.empty() ? "-amount" : _amounts.ending;
    _way = Travel(_amounts.two_sided ? -1.0f : 0.0f, 1, _amounts.step, {}, 0, _amounts.marks);
    set_touchable(true);
}

float Celled::fit(float amount) const
{
    return std::isfinite(amount) ? LV_CLAMP(_way.min(), amount, 1.0f) : 0;
}

bool Celled::put_on(int index, bool on)
{
    State &one = _cells[static_cast<size_t>(index)];
    if (one.on == on) {
        return false;
    }
    one.on = on;
    invalidate();
    changed();
    tell_on(index);
    return true;
}

bool Celled::put_amount(int index, float amount)
{
    State &one = _cells[static_cast<size_t>(index)];
    amount = fit(amount);
    if (one.amount == amount) {
        return false;
    }
    one.amount = amount;
    invalidate();
    changed();
    outdated(index);
    tell_amount(index);
    return true;
}

void Celled::say_amount(int index, float amount)
{
    if (!waits(index, [this, index, amount] { index < count() ? say_amount(index, amount) : void(); })) {
        _cells[static_cast<size_t>(index)].amount = fit(amount);
        invalidate();
        changed();
    }
}

std::optional<std::string> Celled::own_words(int index) const
{
    const Says *says = amount_says(index);
    return says ? says->own(_cells[static_cast<size_t>(index)].amount, [&](float one) { return fit(one); }) : std::nullopt;
}

bool Celled::nudged(int index, int steps)
{
    _leaving = 0;
    return steps && index >= 0 && index < count() && put_amount(index, _way.moved(_cells[static_cast<size_t>(index)].amount, LV_CLAMP(-1000000, steps, 1000000)));
}

void Celled::dialed(int index, int steps)
{
    if (index >= 0 && index < count()) {
        _used = _used || (steps && _down == index);     // That is what it is held for, wherever the turning comes from
        int leaving = _leaving;
        const float to = _way.turned(_cells[static_cast<size_t>(index)].amount, steps, 1, leaving);
        _leaving = leaving;
        if (steps && _down == index) {
            hand_has(index);                            // From the first step on, and not from the press: who has turned nothing has nothing
        }
        put_amount(index, to);
    }
}

std::function<void()> Celled::owes()
{
    return _down >= 0 && _down < count() ? let_go_later(_down) : std::function<void()>();
}

void Celled::activate(int stop)
{
    if (stop >= 0 && stop < count()) {
        put_on(stop, !_cells[static_cast<size_t>(stop)].on);
    }
}

void Celled::let_up()
{
    const int was = std::exchange(_down, -1);
    if (was >= 0 && was < count()) {
        invalidate();
        changed();
        hand_gone(was);
        tell_held(was, false);
    }
}

bool Celled::take(int index)
{
    const Ref<Celled> self(this);
    if (_down >= 0) {                                   // Taken by what a callback did in between. Each that was told of ends
        let_up();
    }
    if (!self || _down >= 0 || index < 0 || index >= count()) {
        return false;
    }
    _used = false, _leaving = 0;
    _down = index;
    invalidate();
    changed();
    tell_held(index, true);
    return true;
}

void Celled::pushed(bool down)
{
    if (down) {
        take(stage()->focused_stop());
        return;
    }
    const Ref<Component> self(this);
    const int was = _down;
    let_up();
    // Not if it lets go because it can't be used any more
    if (self && was >= 0 && !_used && enabled() && offered() && stage()->on_top(*this)) {
        activate(was);
    }
}

void Celled::turned(int steps)
{
    if (_down >= 0) {
        _used = true;
        dialed(_down, steps);
    }
}

bool Celled::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        const lv_point_t at = {touch.x, touch.y};
        for (int i = 0; i < count(); i++) {             // Not what else there may be, such as the length of a pattern
            if (stop_box(i).contains(at.x, at.y) && can_use(i)) {
                if (!stage()->keep_down(*this, true) || i >= count()) {
                    return false;       // What was down before had something to say, and this is gone or covered
                }
                take(i);
                break;
            }
        }
    } else if (touch.phase != Touch::Drag && _down >= 0) {      // tapped() comes after this, unless the finger went elsewhere
        stage()->keep_down(*this, false);
        let_up();
    }
    return false;
}

void Celled::tapped(int x, int y)
{
    if (std::exchange(_used, false)) {
        return;
    }
    Component::tapped(x, y);
}

int Celled::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(14));
}

std::string Celled::percent(int index) const
{
    if (const std::optional<std::string> own = own_words(index)) {
        return own->empty() ? word("not_known") : *own;
    }
    return number_text(_cells[static_cast<size_t>(index)].amount * 100, _amounts.step * 100, "%");
}

std::string Celled::words(int index) const
{
    const State &one = _cells[static_cast<size_t>(index)];
    return joined({one.on || one.amount != 0 ? word(one.on ? "cell_on" : "cell_kept", {{"amount", percent(index)}}) : word("cell_off"), is_held(index) ? word("held") : std::string()});
}

void Celled::describe_one(std::vector<Affordance> &to, int index, const std::string &id, const std::string &amount_id, const std::string &label) const
{
    const State &is = _cells[static_cast<size_t>(index)];
    Affordance one = about(Kind::Toggle);
    one.id = id;
    const std::string own = heard_name("on", {});           // The kit has no word for it: it is what the whole is called
    one.label = own.empty() ? label : word("label_and_part", {{"label", label}, {"part", own}});
    one.on = is.on;
    one.held = is_held(index);
    to.push_back(std::move(one));
    one = about(Kind::Range);
    one.id = amount_id;
    one.label = word("label_and_part", {{"label", label}, {"part", heard_name("amount", word("part_amount"))}});
    one.value = is.amount;
    one.min = _way.min(), one.max = 1, one.step = _amounts.step, one.marks = _way.marks();
    if (_amounts.reset_to) {
        one.standard = fit(*_amounts.reset_to);
    }
    one.says = own_words(index);
    to.push_back(std::move(one));
}

Result Celled::operate_on(int index, const Operation &operation)
{
    if (operation.op == Op::Flip) {
        if (!operation.on) {
            return Result::BadArguments;
        }
        put_on(index, *operation.on);
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || (operation.value != 0 && operation.value != 1)) {
        return Result::BadArguments;
    }
    put_on(index, operation.value == 1);
    return Result::Done;
}

Result Celled::operate_amount(int index, const Operation &operation)
{
    if (operation.op == Op::Nudge) {
        return nudged(index, operation.delta) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    _leaving = 0;
    put_amount(index, _way.fit(operation.value));
    return Result::Done;
}

Box Celled::amount_box(Box box) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int pad = tiny ? 2 : LV_MAX(3, box.w / 8), high = tiny ? 1 : LV_MAX(3, LV_MIN(t.px(7), box.h / 7));
    return {box.x + pad, box.bottom() - pad - high, box.w - 2 * pad, high};
}

void Celled::paint_one(Painter &p, Box box, int index, const std::string &label, bool with_amount) const
{
    const Theme &t = theme();
    State one = _cells[static_cast<size_t>(index)];
    const bool two_sided = _amounts.two_sided;
    if (!with_amount) {                                 // It is only held, and lit by that
        one.on = is_held(index);
        one.amount = 0;
    }
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int radius = stop_radius(index), line = tiny ? 1 : LV_MAX(1, t.px(2));
    const CellColors look = cell_colors(t, one.color ? *one.color : tone_color(t, _tone), one.on, with_amount ? fabsf(one.amount) : 1, behind());
    p.rect(box, radius, look.line);
    p.rect(box.inset(line), LV_MAX(0, radius - line), look.fill);
    const bool pressed = (state() & PRESSED) && pressed_stop() == index;
    if ((is_held(index) || pressed) && !(tiny && box.h < 8)) {          // A second edge, inside of the first
        const int wide = tiny ? 1 : LV_MAX(2, t.px(4));
        p.frame(box.inset(line + (bit ? line : 0)), LV_MAX(0, radius - line), bit ? look.bar : is_held(index) ? cell_ring(t, look.fill) : look.ink, wide);
    }
    // How much, along the lower edge. Less than nothing goes the other way from the middle
    const Box way = amount_box(box);
    const int pad = way.x - box.x, high = way.h, low = way.y;
    const int zero = way.x + (two_sided ? way.w / 2 : 0), length = to_whole(fabsf(one.amount) * static_cast<float>(two_sided ? way.w - way.w / 2 : way.w));
    if (!bit && with_amount && (one.on || one.amount != 0)) {
        p.rect(way, high / 2, look.rest);
    }
    if (one.amount != 0) {
        p.rect({one.amount < 0 ? zero - LV_MAX(1, length) : zero, low, LV_MAX(1, length), high}, tiny ? 0 : high / 2, look.bar);
    }
    if (two_sided && with_amount && (one.on || one.amount != 0) && !(tiny && box.w < 9)) {
        p.rect({zero - (tiny ? 0 : line / 2), low - (tiny ? 1 : t.px(3)), tiny ? 1 : line, high + (tiny ? 1 : t.px(6))}, 0, look.bar);
    }
    if (!label.empty() && !tiny) {
        const Face &face = text_width(t.fonts.text, label) + 2 * pad > box.w ? t.fonts.small : t.fonts.text;
        p.text(face, label, {box.x + pad / 2, box.y + pad / 2, box.w - pad, low - box.y - pad / 2}, Align::Center, look.ink);
    }
}

// --- Cell ---------------------------------------------------------------------------------------------------------

Cell::Cell(lv_obj_t *parent, CellOptions options) : Celled(parent, id_or(options.id, options.label, "cell"), options.label, {options.two_sided, options.step, options.amount_marks, options.amount_reset_to, options.amount_ending}, options.tone), _options(std::move(options))
{
    _options.amount_ending = amount_ending();
    set_width(_options.width);
    _cells = {{_options.on, fit(_options.amount), _options.held, _options.color}};
}

void Cell::set(bool on, float amount)
{
    _cells[0].on = on;
    say_amount(0, amount);
    invalidate();
    changed();
}

void Cell::set_amount_says(Says says)
{
    _options.amount_says = std::move(says);
    changed();
}

void Cell::set_held(bool held)
{
    _cells[0].kept = held;
    invalidate();
    changed();
}

Extent Cell::measure(int width)
{
    const int size = _options.size > 0 ? _options.size : sizes::CELL.of(theme());
    return {width == NATURAL ? size : width, _options.height > 0 ? _options.height : size};
}

void Cell::paint(Painter &p)
{
    paint_part(p, can_use(0), bounds(), [&] { paint_one(p, bounds(), 0, label(), !_options.momentary); });
}

std::optional<Component::PartMark> Cell::part_mark(const std::string &part) const
{
    if (part == "on") {
        return mark_of(0);
    }
    const Box way = amount_box(bounds());
    return part == "amount" && !_options.momentary ? std::optional<PartMark>(PartMark{way, way.h / 2, _cells[0].on}) : std::nullopt;
}

// With nothing left that a hand could do there it isn't held any more either
void Cell::parts_changed()
{
    if (_down >= 0 && !can_use(0)) {
        const Ref<Component> self(this);
        stage()->keep_down(*this, false);
        self ? pushed(false) : void();
    }
}

void Cell::activate(int stop)
{
    if (off("on")) {
        return;                             // Only its amount can be changed
    }
    if (!_options.momentary) {
        Celled::activate(stop);
    } else if (stop == 0) {
        call(_options.on_press);
    }
}

void Cell::reset_amount()
{
    if (_options.amount_reset_to && !_options.momentary) {
        put_amount(0, *_options.amount_reset_to);
    }
}

std::function<void()> Cell::let_go_later(int) const
{
    return !_options.on_hold ? std::function<void()>() : [told = _options.on_hold] { told(false); };
}

void Cell::describe(std::vector<Affordance> &to) const
{
    const std::string name = label().empty() ? word("cell") : label();
    if (_options.momentary) {
        Affordance one = about(Kind::Action);
        one.label = name;
        one.held = is_held();
        say_off(one, "on");
        to.push_back(std::move(one));
    } else {
        describe_one(to, 0, id(), id() + amount_ending(), name);
        say_off(to[to.size() - 2], "on"), say_off(to.back(), "amount");
    }
}

std::string Cell::reads() const
{
    return word("label_and_value", {{"label", label().empty() ? word("cell") : label()}, {"value", _options.momentary ? word(is_held() ? "held" : "not_held") : words(0)}});
}

Result Cell::perform(const std::string &which, const Operation &operation)
{
    if (_options.momentary) {
        const Result can = press_only(operation);
        if (can == Result::Done) {
            activate(0);
        }
        return can;
    }
    return which == id() ? operate_on(0, operation) : operate_amount(0, operation);
}

Ref<Cell> cell(lv_obj_t *parent, CellOptions options)
{
    return make_with<Cell>(parent, std::move(options));
}

// --- CellGrid -----------------------------------------------------------------------------------------------------

CellGrid::CellGrid(lv_obj_t *parent, CellGridOptions options) : Celled(parent, id_or(options.id, options.label, "grid"), options.label, {options.two_sided, options.step, options.amount_marks, options.amount_reset_to, options.amount_ending}, options.tone), _options(std::move(options))
{
    give_ids(_options.rows), give_ids(_options.columns);
    _cells.resize(_options.columns.empty() ? 0 : _options.rows.size() * _options.columns.size());
    name_them();
    set_cells(_options.cells);
    set_width(_options.width);
}

void CellGrid::name_them()
{
    _ids.clear(), _endings.clear();
    std::vector<std::string> names;
    for (const bool amount : {false, true}) {
        for (int i = 0; i < stops(); i++) {
            names.push_back("-" + row(i).id + "-" + column(i).id + (amount ? amount_ending() : std::string()));
        }
    }
    _ids = names;
    give_ids(_ids, names);                              // A row "a" with a column "b-c" isn't a row "a-b" with a column "c"
    for (const std::string &one : _ids) {
        _endings += (_endings.empty() ? "" : " ") + one;
    }
}

int CellGrid::find(const std::string &row, const std::string &column) const
{
    for (int i = 0; i < stops(); i++) {
        if (this->row(i).id == row && this->column(i).id == column) {
            return i;
        }
    }
    return -1;
}

std::vector<GridCell> CellGrid::cells() const
{
    std::vector<GridCell> all;
    for (int i = 0; i < stops(); i++) {
        const State &one = _cells[static_cast<size_t>(i)];
        if (one.on || one.amount != 0 || one.kept || one.color) {
            all.push_back({row(i).id, column(i).id, one.on, one.amount, one.color, one.kept});
        }
    }
    return all;
}

// One that is named twice is what is said of it first, as everywhere: what a person changes in it is kept there, too
void CellGrid::set_cells(const std::vector<GridCell> &cells)
{
    const int down = held_by_hand();
    const float amount = down >= 0 ? _cells[static_cast<size_t>(down)].amount : 0;
    std::fill(_cells.begin(), _cells.end(), State());
    std::vector<bool> said(_cells.size());
    for (const GridCell &one : cells) {
        if (const int at = find(one.row, one.column); at >= 0 && !said[static_cast<size_t>(at)]) {
            said[static_cast<size_t>(at)] = true;
            _cells[static_cast<size_t>(at)] = {one.on, fit(one.amount), one.held, one.color};
        }
    }
    if (down >= 0 && has_finger(down)) {                // The one that a hand holds goes by the hand
        say_amount(down, std::exchange(_cells[static_cast<size_t>(down)].amount, amount));
    }
    invalidate();
    changed();
}

void CellGrid::set_names(std::vector<Choice> rows, std::vector<Choice> columns)
{
    give_ids(rows), give_ids(columns);
    std::vector<std::pair<std::string, std::string>> before;
    for (int i = 0; i < stops(); i++) {
        before.push_back({row(i).id, column(i).id});
    }
    const std::vector<State> states = _cells;
    const int down = _down;
    const std::function<void()> ends = owes();          // By the names that it had
    _options.rows = std::move(rows), _options.columns = std::move(columns);
    _cells.assign(_options.columns.empty() ? 0 : _options.rows.size() * _options.columns.size(), State());
    const auto now_at = [&](int stop) { return stop >= 0 && stop < static_cast<int>(before.size()) ? find(before[static_cast<size_t>(stop)].first, before[static_cast<size_t>(stop)].second) : -1; };
    for (int i = 0; i < static_cast<int>(states.size()); i++) {
        if (const int to = now_at(i); to >= 0) {
            _cells[static_cast<size_t>(to)] = states[static_cast<size_t>(i)];
        }
    }
    _down = down < 0 ? -1 : now_at(down);               // What a hand holds stays held, or is gone
    name_them();
    resize();
    stage()->rearranged(*this, now_at);
    if (down >= 0 && _down < 0 && ends) {
        const Busy busy(*this);
        ends();
    }
}

void CellGrid::nudge(const std::string &row, const std::string &column, int steps)
{
    if (const int at = find(row, column); at >= 0) {
        dialed(at, steps);
    }
}

std::function<void()> CellGrid::let_go_later(int index) const
{
    return !_options.on_hold ? std::function<void()>() : [told = _options.on_hold, row = row(index).id, column = column(index).id] { told(row, column, false); };
}

std::string CellGrid::name(int index) const
{
    const auto name_of = [](const Choice &one) { return one.label.empty() ? one.id : one.label; };
    return word("label_and_part", {{"label", name_of(row(index))}, {"part", name_of(column(index))}});
}

int CellGrid::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

int CellGrid::over() const
{
    const Theme &t = theme();
    return t.metrics.tiny || std::all_of(_options.columns.begin(), _options.columns.end(), [](const Choice &one) { return one.label.empty() && !one.icon; }) ? 0 : LV_MAX(static_cast<int>(t.fonts.small.cap), std::any_of(_options.columns.begin(), _options.columns.end(), [](const Choice &one) { return one.icon; }) ? t.icon(Size::Small) : 0) + t.px(12);
}

int CellGrid::beside(int width) const
{
    const Theme &t = theme();
    int wide = 0;
    for (const Choice &one : _options.rows) {
        wide = LV_MAX(wide, one.icon ? t.icon(Size::Small) : text_width(t.fonts.small, one.label));
    }
    return t.metrics.tiny || !wide ? 0 : LV_MIN(wide + 1, width * 3 / 10) + t.px(12);
}

Extent CellGrid::side(int width) const
{
    const Theme &t = theme();
    const int gap = sizes::CELL_GAP.of(t), most = _options.size > 0 ? _options.size : sizes::GRID_CELL.of(t), count = LV_MAX(1, across());
    const int wide = LV_MAX(1, (width - beside(width) - (count - 1) * gap) / count);
    return {LV_MIN(wide, LV_MAX(most, most * 3 / 2)), LV_MIN(LV_MAX(wide, t.metrics.tiny ? 6 : t.px(36)), most)};
}

Extent CellGrid::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        width = t.metrics.column();
        width = LV_MIN(width, beside(width) + across() * side(width).w + LV_MAX(0, across() - 1) * sizes::CELL_GAP.of(t));
    }
    const int rows = stops() ? static_cast<int>(_options.rows.size()) : 0;
    return {width, LV_MAX(1, head() + (rows ? over() + rows * side(width).h + (rows - 1) * sizes::CELL_GAP.of(t) : t.fonts.small.cap + 2))};
}

Box CellGrid::stop_box(int stop) const
{
    if (!across() || stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const Extent one = side(bounds().w);
    const int gap = sizes::CELL_GAP.of(theme()), all = beside(bounds().w) + across() * one.w + (across() - 1) * gap, left = LV_MAX(0, (bounds().w - all) / 2) + beside(bounds().w);
    return {left + stop % across() * (one.w + gap), head() + over() + stop / across() * (one.h + gap), one.w, one.h};
}

void CellGrid::paint(Painter &p)
{
    const Theme &t = theme();
    const Face &small = t.fonts.small;
    const bool tiny = t.metrics.tiny;
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    const int at = _down >= 0 ? _down : focused_stop();
    // Across from its label: what the one that somebody is on has. By its name, as the names of the others are cut where there is little room
    const std::string says = at < 0 || at >= stops() ? std::string() : _cells[static_cast<size_t>(at)].amount != 0 || _cells[static_cast<size_t>(at)].on ? percent(at) : word("cell_off");
    const int wide = says.empty() ? 0 : LV_MIN(text_width(t.body(), says) + 1, bounds().w / 2);
    p.text(t.body(), says, {bounds().w - wide, 0, wide, head()}, Align::Right, ink);
    p.text(t.body(), at < 0 || at >= stops() ? label() : name(at), {tiny ? 0 : t.px(4), 0, bounds().w - wide - t.metrics.gap, head()}, Align::Left, ink);
    if (!stops()) {
        p.text(small, word("none"), {0, head(), bounds().w, small.cap + 2}, Align::Left, muted);
        return;
    }
    const auto header = [&](const Choice &one, Box box, Align align, bool here) {
        if (one.icon) {
            const int size = t.icon(Size::Small);
            p.icon(*one.icon, align == Align::Right ? box.right() - size / 2 : box.cx(), box.cy(), size, here ? ink : muted);
        } else {
            p.text(small, one.label, box, align, here ? ink : muted);
        }
    };
    for (int i = 0; over() && i < across(); i++) {
        const Box box = stop_box(i);
        header(_options.columns[static_cast<size_t>(i)], {box.x - 2, head(), box.w + 4, over() - t.px(12)}, Align::Center, at >= 0 && at % across() == i);
    }
    for (int i = 0; beside(bounds().w) && i < static_cast<int>(_options.rows.size()); i++) {
        const Box box = stop_box(i * across());
        header(_options.rows[static_cast<size_t>(i)], {box.x - beside(bounds().w), box.y, beside(bounds().w) - t.px(12), box.h}, Align::Right, at >= 0 && at / across() == i);
    }
    for (int i = 0; i < stops(); i++) {
        paint_one(p, stop_box(i), i, {});
    }
}

void CellGrid::describe(std::vector<Affordance> &to) const
{
    for (int i = 0; i < stops(); i++) {
        describe_one(to, i, id() + _ids[static_cast<size_t>(i)], id() + _ids[static_cast<size_t>(i + stops())], name(i));
    }
}

// Only those that have something to say, as there may be many
std::string CellGrid::reads() const
{
    std::vector<std::string> all;
    for (int i = 0; i < stops(); i++) {
        if (_cells[static_cast<size_t>(i)].on || _cells[static_cast<size_t>(i)].amount != 0 || is_held(i)) {
            all.push_back(word("label_and_value", {{"label", name(i)}, {"value", words(i)}}));
        }
    }
    const std::string says = all.empty() ? word("all_off") : joined(all);
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

Result CellGrid::perform(const std::string &which, const Operation &operation)
{
    for (int i = 0; i < 2 * stops(); i++) {
        if (which == id() + _ids[static_cast<size_t>(i)]) {
            return i < stops() ? operate_on(i, operation) : operate_amount(i - stops(), operation);
        }
    }
    return Result::Unknown;
}

Ref<CellGrid> cell_grid(lv_obj_t *parent, CellGridOptions options)
{
    return make_with<CellGrid>(parent, std::move(options));
}

} // namespace arx
