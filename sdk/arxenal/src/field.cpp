#include "../field.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>
#include "../choose.hpp"
#include "../letters.hpp"
#include "../net.hpp"

namespace arx {

// --- Field --------------------------------------------------------------------------------------------------------

// From the id of its word, as that word may be in any language
static std::string id_of(std::string what)
{
    std::replace(what.begin(), what.end(), '_', '-');
    return what;
}

Field::Field(lv_obj_t *parent, std::string id, std::string label, const char *what, int width)
    : Component(parent, id.empty() && label.empty() ? id_of(what) : std::move(id), std::move(label)), _what(what)
{
    set_width(width);
    set_touchable(true);
}

void Field::set_required(bool required)
{
    if (required != _required) {
        _required = required;
        resize();
        changed();
    }
}

void Field::set_allow_empty(std::optional<bool> allow)
{
    if (allow != _allow_empty) {
        _allow_empty = allow;
        resize();
        changed();
    }
}

void Field::allow_and_require(std::optional<bool> allow, bool required)
{
    _none = _none && (required || allow.value_or(empty_by_itself()));
    _allow_empty = allow;
    if (none_room()) {
        resize();
    }
    set_required(required);
}

Reason Field::why_not() const
{
    return !_known ? because("not_known") : _none ? no_value() : why_it_wont();
}

void Field::has_none()
{
    begin_again();
    _known = _none = true;
    resize();
    changed();
}

void Field::clear()
{
    if (can_have_none()) {
        has_none();
    }
}

void Field::set_unknown()
{
    if (_known) {
        begin_again();
        _known = _none = false;
        resize();
        changed();
    }
}

// What is still missing isn't wrong yet
static bool is_wrong(const Reason &why)
{
    return why && why.id != "required" && why.id != "incomplete" && why.id != "not_known";
}

// --- The place for none, at the end of its box

static int field_pad(const Theme &theme)
{
    return sizes::FIELD_PAD.of(theme);
}

int Field::none_room() const
{
    return _allow_empty.value_or(false) && !_required && can_offer_none() ? theme().metrics.tiny ? 13 : theme().px(48) : 0;
}

Box Field::none_box() const
{
    return {bounds().w - field_pad(theme()) - none_room(), head(), none_room(), bounds().h - head()};
}

// A person says that there is none, in one go: they are done with it, too
void Field::activate(int)
{
    const Ref<Field> self(this);
    const Busy busy(*this);
    if (!on_none() || !take_dial(0)) {
        return;
    }
    const ByHand hand(*this);
    typed_anew();
    take_whole_text({});
}

bool Field::tapped_none(int x, int y)
{
    if (!has_none_place() || !none_box().contains(x, y)) {
        return false;
    }
    if (can_be_used() && take_dial(parts_there())) {
        activate(parts_there());
    }
    return true;
}

// Across from the label. What was just refused comes first, and then what is wrong
std::string Field::aside_words() const
{
    if (_refused) {
        return _refused.words;
    }
    const Reason why = why_not();
    if (!is_wrong(why) && !now().empty()) {
        return now_words();
    }
    if (on_none() || (!why && _allow_empty.value_or(false) && is_empty())) {
        return word("none");
    }
    return why ? why.words : note();
}

int Field::dialed() const
{
    return on_none() ? 0 : LV_CLAMP(0, stage()->focused() == this ? stage()->focused_stop() : 0, parts_there() - 1);
}

void Field::taken()
{
    _place = 0;
}

std::string Field::without_spaces(const std::string &text)
{
    static const char *const SPACES = " \t\r\n";
    const size_t from = text.find_first_not_of(SPACES);
    return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(SPACES) - from + 1);
}

void Field::refuse(Reason why)
{
    _refused = std::move(why);
    invalidate();
}

void Field::forgive()
{
    if (_refused) {
        _refused = {};
        invalidate();
    }
}

void Field::say_done()
{
    if (!ends()) {
        return;
    }
    const Busy busy(*this);
    _begun.at(what_is_in_it());
    tell_done();                    // Last, as it may delete anything
}

void Field::gone_from()
{
    if (can_be_used() && _begun.other() && is_valid()) {
        say_done();
    }
}

bool Field::enter_key()
{
    if (!ends() || !can_type() || !held()) {
        return false;
    }
    const Ref<Field> self(this);
    const Busy busy(*this);
    if (is_valid()) {               // Or it says why not, and somebody goes on with it
        say_done();
        if (self && held()) {
            stage()->let_go();
        }
    }
    return true;
}

void Field::stay_in()
{
    if (const int last = LV_MAX(0, stops() - 1); stage()->focused() == this && stage()->focused_stop() > last) {
        stage()->rearranged(*this, [last](int stop) { return LV_MIN(stop, last); });
    }
}

void Field::typed_anew()
{
    _run.clear();
    _typed.clear();
    _cleared = false;
}

void Field::turned(int steps)
{
    _run.clear();
    _typed.clear();
    forgive();
    if (!_known) {
        return;                     // Nobody knows what one step more would be
    }
    const ByHand hand(*this);
    change(dialed(), steps, places(dialed()) ? _place : -1);
}

// --- What is typed

bool Field::can_type() const
{
    return enabled() && offered() && stage()->on_top(*this);
}

Field::Typed Field::typed_number(const std::string &run, int most, int &to)
{
    return !net::parse_number(run, most, to) ? Typed::Refused : to == 0 || to * 10 > most ? Typed::Full : Typed::More;
}

Field::Typed Field::typed_hex(const std::string &run, int digits, int &to)
{
    if (run.empty() || static_cast<int>(run.size()) > digits || !std::all_of(run.begin(), run.end(), octets::is_digit)) {
        return Typed::Refused;
    }
    to = static_cast<int>(std::stoul(run, nullptr, 16));
    return static_cast<int>(run.size()) == digits ? Typed::Full : Typed::More;
}

void Field::go_to(int part)
{
    if (!take_dial(LV_CLAMP(0, part, parts_there() - 1), true)) {
        return;
    }
    _run.clear();
    _cleared = false;
}

void Field::enter(const std::string &letter)
{
    if (!can_type() || letter.empty()) {
        return;
    }
    forgive();
    const Ref<Field> self(this);
    const Busy busy(*this);
    const ByHand hand(*this);
    if (!held() && !take_dial(dialed(), true)) {
        return;
    }
    const std::string all = _typed + letter;
    if (take_whole(all)) {
        if (self) {
            go_to(parts_there() - 1);
        }
    } else if (self) {
        enter_letter(letter);
    }
    if (self) {
        _typed = all;
        invalidate();
    }
}

void Field::enter_letter(const std::string &letter)
{
    const Ref<Field> self(this);
    const int part = dialed(), to = letter.size() == 1 ? goes_to(letter[0], part) : -1;
    if (to >= 0) {
        if (!_run.empty() || to != part + 1) {          // Right after a part that was full by itself, its separator is behind already
            go_to(to);
        }
        return;
    }
    const std::string run = _run + letter;
    const Typed came = enter_part(part, run);           // Calls back
    if (!self) {
        return;
    }
    if (came == Typed::Refused) {
        if (!_run.empty() && part + 1 < parts_there()) {      // It is for the next one
            go_to(part + 1);
            enter_letter(letter);
        }
        return;
    }
    _run = run;
    _cleared = false;
    if (came == Typed::Full && part + 1 < parts_there()) {
        go_to(part + 1);
    } else if (came == Typed::Full) {
        ended();
    }
}

// The last letter that was typed here, or else all of the part, and then it goes to the part before
void Field::erase()
{
    if (!can_type()) {
        return;
    }
    forgive();
    const Ref<Field> self(this);
    const Busy busy(*this);
    const ByHand hand(*this);
    if (!held() && !take_dial(dialed(), true)) {
        return;
    }
    _typed.clear();
    const int part = dialed();
    if (_run.size() > 1) {
        const std::string run = _run.substr(0, _run.size() - 1);
        enter_part(part, run);
        if (self) {
            _run = run;
        }
    } else if (!_known || _none) {      // There is nothing to take away
        go_to(part - 1);
    } else if (part > 0 && is_blank(part)) {
        go_to(part - 1);
        empty_part(part - 1);
        if (self) {
            _cleared = true;
        }
    } else if (!_cleared) {
        _run.clear();
        empty_part(part);
        if (self) {
            _cleared = true;
        }
    } else if (part > 0) {
        go_to(part - 1);
    }
}

void Field::paste(const std::string &text)
{
    if (!can_type()) {
        return;
    }
    const std::string all = without_spaces(text);
    if (all.empty()) {
        return;                 // Nothing was pasted
    }
    const Ref<Field> self(this);
    const Busy busy(*this);
    const ByHand hand(*this);
    if (!take(all)) {
        const Reason why = why_not(all);
        refuse(why ? why : because("not_valid"));
    } else if (self) {
        typed_anew();
        forgive();
    }
}

bool Field::next_part()
{
    _run.clear();
    if (_place + 1 >= places(dialed())) {
        return false;
    }
    _place++;
    return true;
}

static int digit_width(const Face &face, bool hex)
{
    int most = 0;
    for (const char *digit = hex ? "0123456789abcdef" : "0123456789"; *digit; digit++) {
        most = LV_MAX(most, text_width(face, digit, 1));
    }
    return most;
}

static int field_row(const Theme &theme, const Face &face)
{
    return theme.metrics.tiny ? face.cap + sizes::FIELD_ROW.tiny : LV_MAX(face.cap + theme.px(22), sizes::FIELD_ROW.of(theme));
}

int Field::head() const
{
    const Theme &t = theme();
    return label().empty() && !has_note() && !_required && now().empty() ? 0 : sizes::FIELD_HEAD.of(t);
}

// For an icon after the text of a piece, or alone
static int icon_room(const Theme &theme, bool alone)
{
    return theme.metrics.tiny ? 11 : theme.icon(Size::Small) * 8 / 10 + (alone ? 0 : theme.px(8));
}

int Field::width_of(const Piece &piece, const Face &face) const
{
    const int text = LV_MAX(text_width(face, piece.text), piece.digits * digit_width(face, piece.hex)) + (piece.icon ? icon_room(theme(), piece.text.empty()) : 0);
    const int pad = piece.pad >= 0 ? piece.pad : piece.count ? sizes::PART_PAD.at_466 : 1;
    return text + (theme().metrics.tiny ? (piece.pad > 1 ? 4 : 0) : 2 * theme().px(static_cast<float>(pad)));
}

// As large as possible in as few rows as possible, but rather two rows than small ones
void Field::fit(int room)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Face *const faces[] = {&t.fonts.title, &t.fonts.text, &t.fonts.small};
    const std::vector<Piece> all = pieces(true);
    for (const int rows : {1, 2, 3, 4}) {
        for (int i = tiny ? 2 : 0; i < (rows == 1 && breaks() && !tiny ? 2 : 3); i++) {
            std::vector<int> wide(static_cast<size_t>(rows));
            size_t row = 0;
            for (const Piece &piece : all) {
                row = piece.count ? static_cast<size_t>(row_of(piece.first, rows)) : row;
                wide[row] += width_of(piece, *faces[i]);
            }
            _rows = rows;
            _face = faces[i];
            if (*std::max_element(wide.begin(), wide.end()) <= room) {
                return;
            }
        }
        if (!breaks()) {
            return;             // As small as it gets
        }
    }
}

Extent Field::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        width = t.metrics.column();
    }
    _rows = 1;
    _face = &t.body();
    if (!scrolls()) {
        fit(width - 2 * field_pad(t) - aside() - beyond() - none_room());
    }
    const int rows = _rows * field_row(t, *_face);
    return {width, head() + LV_MAX(t.control(Size::Medium), rows + sizes::FIELD_MORE.of(t))};
}

Extent Field::measure_wrapped(int width)
{
    const Theme &t = theme();
    width = width == NATURAL ? t.metrics.column() : width;
    _face = &t.body();
    _rows = 1;
    const int room = width - 2 * field_pad(t);
    int used = 0;
    for (const Piece &piece : pieces(false)) {
        const int wide = width_of(piece, *_face);
        _rows += used && used + wide > room ? 1 : 0;
        used = used && used + wide > room ? wide : used + wide;
    }
    return {width, head() + LV_MAX(t.control(Size::Medium), _rows * field_row(t, *_face) + sizes::FIELD_MORE.of(t))};
}

std::vector<Field::Cell> Field::cells() const
{
    const Theme &t = theme();
    const Face &face = *_face;
    const int left = field_pad(t) + aside(), room = bounds().w - left - field_pad(t) - beyond() - none_room(), high = field_row(t, face);
    const bool open = held(), rows = open || keeps_rows();
    std::vector<Cell> cells;
    int all = 0;
    static const Piece UNKNOWN = {"--", 0, 1, 0, false, true};
    for (Piece &piece : _known || !_run.empty() ? pieces(open) : std::vector<Piece>{UNKNOWN}) {
        const int wide = width_of(piece, face);
        cells.push_back({std::move(piece), {0, 0, wide, high}});
        all += wide;
    }
    // Open, each part has its row. Shortened, they follow each other.
    std::vector<int> wide(1);
    for (size_t i = 0; i < cells.size(); i++) {
        const Piece &piece = cells[i].piece;
        const int next = i + 1 < cells.size() && !cells[i + 1].piece.count ? cells[i + 1].box.w : 0;
        const bool starts = rows ? row_of(piece.first, _rows) >= static_cast<int>(wide.size()) : wide.back() && wide.back() + cells[i].box.w + next > room;
        if (_rows > 1 && all > room && piece.count && starts) {
            wide.push_back(0);
        }
        cells[i].box.y = static_cast<int>(wide.size()) - 1;
        wide.back() += cells[i].box.w;
    }
    const int top = head() + (bounds().h - head() - static_cast<int>(wide.size()) * high) / 2;
    int row = -1, x = 0;
    for (Cell &cell : cells) {
        if (cell.box.y != row) {
            row = cell.box.y;
            x = left + LV_MAX(0, (room - wide[static_cast<size_t>(row)]) / 2);
        }
        cell.box.x = x;
        cell.box.y = top + row * high;
        x += cell.box.w;
    }
    if (scrolls() && all > room) {              // The part that the dial is on is in view
        int by = 0;
        for (const Cell &cell : cells) {
            if (focused_stop() >= 0 && cell.piece.has(dialed())) {
                by = LV_CLAMP(0, cell.box.cx() - left - room / 2, all - room);
            }
        }
        for (Cell &cell : cells) {
            cell.box.x -= by;
            cell.box.w = cells.size() == 1 ? room : cell.box.w;
            cell.seen = cell.box.x >= left && cell.box.right() <= left + room;
        }
    }
    return cells;
}

Box Field::stop_box(int stop) const
{
    if (has_none_place() && stop == parts_there()) {
        return none_box().inset(0, theme().metrics.tiny ? 1 : theme().px(3));
    }
    for (const Cell &cell : cells()) {
        if (cell.piece.has(stop)) {
            return theme().metrics.tiny ? cell.box.inset(0, 1) : cell.box.inset(0, theme().px(3));
        }
    }
    return {};
}

int Field::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(12));
}

Box Field::beyond_box() const
{
    return {bounds().w - field_pad(theme()) - none_room() - beyond(), head(), beyond(), bounds().h - head()};
}

// A finger gets all of a part. The mark leaves room for what is beside it.
Box Field::mark() const
{
    if (on_none()) {
        return stop_box(parts_there());
    }
    for (const Cell &cell : cells()) {
        if (cell.piece.has(dialed())) {
            return stop_box(dialed()).inset(theme().metrics.tiny ? 0 : theme().px(static_cast<float>(LV_MAX(4, cell.piece.pad) - 4)), 0);
        }
    }
    return stop_box(dialed());      // It isn't one of the parts
}

Look Field::around() const
{
    Look look = control_look(theme(), theme().skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, behind());
    look.deep = false;
    return look;
}

void Field::paint_after(Painter &p)
{
    if (focused_stop() >= 0) {
        p.focus(mark(), stop_radius(dialed()), held());
    }
}

void Field::paint_head(Painter &p, int top)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, valid = !_refused && !is_wrong(why_not());
    const uint32_t danger = readable(colors.danger.color, behind());
    if (top) {
        const int inset = tiny ? 0 : t.px(4), icon = valid ? 0 : tiny ? 9 : t.icon(Size::Small);
        const std::string right = tiny && !valid ? std::string() : aside_words();
        const Face &name = t.body();
        int end = bounds().w - inset;
        if (!right.empty()) {
            const int wide = LV_MIN(text_width(t.fonts.small, right), bounds().w - inset - icon);
            p.text(t.fonts.small, right, {end - wide, 0, wide, top}, Align::Right, valid ? readable(colors.muted, behind()) : danger);
            end -= wide + (tiny ? 2 : t.px(8));
        }
        if (!valid) {
            p.icon(icons::warning, end - icon / 2, top / 2, icon, danger);
            end -= icon + (tiny ? 2 : t.px(8));
        }
        const int dot = changed_here() ? sizes::FIELD_DOT.of(t) : 0, gap = dot ? (tiny ? 2 : t.px(8)) : 0;
        const int words = LV_MIN(text_width(name, label()) + 1, LV_MAX(0, end - inset - dot - gap));
        p.text(name, label(), {inset, 0, dot ? words : end - inset, top}, Align::Left, colors.background.on);
        if (dot) {
            p.disc(inset + words + gap + dot / 2, top / 2, LV_MAX(1, dot / 2), readable(colors.primary.color, behind(), 3));
        }
    }
}

void Field::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, valid = !_refused && !is_wrong(why_not());
    const int top = head();
    paint_head(p, top);
    const Box all = {0, top, bounds().w, bounds().h - top};
    const int radius = LV_MIN(t.control_radius(all.h), t.px(24));
    const Look around = this->around();
    if (!boxed()) {
        p.box(all, radius, around);
    }
    const uint32_t ground = around.filled ? around.fill : behind();
    if (!valid && !boxed()) {
        p.frame(all, radius, readable(colors.danger.color, ground, 3), tiny ? 1 : 2 * t.stroke());
    }
    if (const int wide = aside()) {
        paint_aside(p, {field_pad(t), top, wide, all.h}, ground);
    }
    if (beyond()) {
        paint_beyond(p, beyond_box(), ground);
    }
    if (has_none_place()) {
        const Box box = none_box();
        p.icon(icons::cross, box.cx(), box.cy(), tiny ? 13 : t.icon(Size::Small), readable(colors.muted, ground));
    }
    const bool holds = held(), shown = focused_stop() >= 0;
    const int now = shown && !on_none() ? dialed() : -1;
    for (const Cell &cell : cells()) {
        if (!cell.seen) {
            continue;
        }
        if (boxed() && cell.piece.count) {
            const Box box = stop_box(cell.piece.first).inset(tiny ? 0 : t.px(2), 0);
            p.box(box, stop_radius(cell.piece.first), around);
            if (!valid) {
                p.frame(box, stop_radius(cell.piece.first), readable(colors.danger.color, ground, 3), tiny ? 1 : 2 * t.stroke());
            }
        }
        uint32_t ink = cell.piece.faint || !cell.piece.count ? readable(colors.muted, ground) : around.ink;
        if (holds && cell.piece.has(now)) {
            Look look = control_look(t, Variant::Solid, Tone::Primary, 0, ground);
            look.deep = false;
            const Box box = mark();
            p.box(box, stop_radius(now), look);
            ink = look.ink;
            if (const int places = this->places(now)) {         // Which digit
                const int text = text_width(*_face, cell.piece.text), left = cell.box.x + (cell.box.w - text) / 2;
                const int from = text_width(*_face, cell.piece.text.substr(0, static_cast<size_t>(_place))), to = text_width(*_face, cell.piece.text.substr(0, static_cast<size_t>(_place) + 1));
                p.rect({left + from, box.bottom() - (tiny ? 1 : t.px(6)), places > _place ? to - from : 0, tiny ? 1 : t.px(3)}, 0, ink);
            }
        }
        if (cell.piece.icon) {
            const int size = tiny ? 11 : t.icon(Size::Small) * 8 / 10, room = icon_room(t, cell.piece.text.empty());
            const int text = text_width(*_face, cell.piece.text), left = cell.box.x + (cell.box.w - text - room) / 2;
            p.text(*_face, cell.piece.text, {left, cell.box.y, text + 1, cell.box.h}, Align::Left, ink);
            p.icon(*cell.piece.icon, left + text + room - size / 2, cell.box.cy(), size, cell.piece.text.empty() ? ink : readable(colors.muted, ground), 1.2f);
            continue;
        }
        p.text(*_face, cell.piece.text, cell.box, Align::Center, ink);
    }
}

// Like a wheel, once it is held: before that, the finger may want to scroll the page
bool Field::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _dragged = 0;
    } else if (touch.phase == Touch::Drag && held() && (_dragged || LV_ABS(touch.dy) >= LV_ABS(touch.dx))) {
        const int steps = -touch.dy / LV_MAX(1, theme().px(20)) - _dragged;
        _dragged += steps;
        if (steps) {
            turned(steps);
        }
        return true;
    }
    return false;
}

void Field::tapped(int x, int y)
{
    if (tapped_none(x, y)) {
        return;
    }
    int on = -1;
    for (int i = 0; i < parts_there() && on < 0; i++) {
        on = stop_box(i).contains(x, y) ? i : -1;
    }
    if (on < 0) {
        stage()->tapped_beside();
        return;
    }
    Component::tapped(x, y);
    if (has_dial() && places(on)) {
        const Box box = stop_box(on);
        _place = LV_CLAMP(0, (x - box.x) * places(on) / LV_MAX(1, box.w), places(on) - 1);
        invalidate();
    }
}

void Field::say(Affordance &one) const
{
    one.required = _required;
    one.why_not = why_not();
}

std::string Field::part_name(int part, const std::string &ending) const
{
    return ending == "-prefix" ? word("part_prefix") : word("part", {{"n", std::to_string(part + 1)}});
}

void Field::describe(std::vector<Affordance> &to) const
{
    Affordance whole = about(Kind::Action);
    const std::string name = called(), now = said();
    whole.label = word("label_and_value", {{"label", name}, {"value", !_known ? word("not_known") : now.empty() || is_empty() ? word("not_set") : now}});
    say(whole);
    to.push_back(std::move(whole));
    for (int i = 0; i < parts(); i++) {
        Affordance one = about(Kind::Range);
        if (number_of(i, one)) {
            one.unknown = !_known;
            if (!_known) {
                one.says.reset();
            }
            one.id += one.unit;
            one.changed = false;            // The whole says so
            one.now.clear();
            one.label = word("label_and_part", {{"label", name}, {"part", part_name(i, one.unit)}});
            one.unit.clear();
            to.push_back(std::move(one));
        }
    }
}

std::string Field::called() const
{
    return label().empty() ? word(_what) : label();
}

// Somebody gave all of it at once
Result Field::take_whole_text(const std::string &text)
{
    const Ref<Field> self(this);
    ask_again();
    if (!take(text)) {
        return Result::BadArguments;
    }
    if (self && !has_answered()) {           // Else what is in it is the app's, and it knows that
        say_done();
    }
    return Result::Done;
}

Result Field::perform(const std::string &which, const Operation &operation)
{
    const ByHand hand(*this);
    if (which == id()) {
        const bool none = operation.none && operation.option.empty();
        if (operation.op == Op::Set && operation.option.empty() && !none) {
            return Result::BadArguments;                // Nothing was said, and that isn't none
        }
        if (operation.op == Op::Set || (operation.op == Op::Invoke && (none || !operation.option.empty()))) {
            return take_whole_text(operation.option);
        }
        if (operation.op == Op::Invoke) {
            stage()->turn_to(this, dialed());
            return Result::Done;
        }
        return Result::Unsupported;
    }
    for (int i = 0; i < parts(); i++) {
        Affordance one;
        if (!number_of(i, one) || id() + one.unit != which) {
            continue;
        }
        if (operation.op == Op::Nudge) {
            if (!_known || operation.delta % (static_cast<int>(one.max - one.min) + 1) == 0) {
                return Result::NoEffect;            // All the way around
            }
            change(i, operation.delta, -1);
            return Result::Done;
        }
        if (operation.op != Op::Set) {
            return Result::Unsupported;
        }
        if (!operation.option.empty() || !(operation.value >= one.min && operation.value <= one.max)) {
            return Result::BadArguments;
        }
        change(i, to_whole(operation.value) - static_cast<int>(one.value), -1);
        return Result::Done;
    }
    return Result::Unknown;
}

// One number and nothing else: it is a range itself
void Field::describe_number(std::vector<Affordance> &to, int value, int min, int max, const std::string &now) const
{
    Affordance one = about(Kind::Range);
    one.label = called();
    one.label = now.empty() || !has_value() ? one.label : word("label_and_value", {{"label", one.label}, {"value", now}});
    one.value = static_cast<float>(value);
    one.unknown = !has_value();                 // It has no number then. Whether there is none, or nobody knows, is in its words
    if (_known && is_empty()) {
        one.says = word("not_set");
    }
    one.min = static_cast<float>(min);
    one.max = static_cast<float>(max);
    say(one);
    to.push_back(std::move(one));
}

Result Field::perform_number(const Operation &operation, int value, int min, int max)
{
    const ByHand hand(*this);
    if (operation.op == Op::Nudge && !has_value()) {
        return Result::NoEffect;
    }
    if (operation.op == Op::Nudge) {        // To its end and no further, as others see a number and not a wheel
        const int to = static_cast<int>(LV_CLAMP(static_cast<int64_t>(min), static_cast<int64_t>(value) + operation.delta, static_cast<int64_t>(max)));
        return to != value && take(std::to_string(to)) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || operation.none) {
        return take_whole_text(operation.option);
    }
    return operation.value >= static_cast<float>(min) && operation.value <= static_cast<float>(max) ? take_whole_text(std::to_string(lroundf(operation.value))) : Result::BadArguments;
}

int turned_by(int value, int steps, int count)
{
    return arx::around(value + steps % count, count);
}

} // namespace arx
