#include "../entry.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// Several of these may well have no label
static std::string id_or(const std::string &id, const std::string &label, const char *what)
{
    return id.empty() && label.empty() ? what : id;
}

// --- Keyboard -----------------------------------------------------------------------------------------------------

Keyboard::Keyboard(lv_obj_t *parent, KeyboardOptions options)
    : Component(parent, id_or(options.id, options.label, "keyboard"), options.label), _options(std::move(options)), _page(has_pages(_options.layout) ? _options.page : KeyPage::Letters)
{
    set_width(_options.width);
    set_touchable(true);
}

void Keyboard::said()
{
    if (!_options.secret) {
        changed();
    }
}

KeyShape Keyboard::shape() const
{
    const Metrics &m = theme().metrics;
    return m.tiny ? KeyShape::Tiny : m.round ? KeyShape::Round : KeyShape::Wide;
}

static int key_high(const Theme &theme)
{
    return (theme.metrics.round ? sizes::KEY_HEIGHT_ROUND : sizes::KEY_HEIGHT).of(theme);
}

static int key_gap(const Theme &theme)
{
    return sizes::KEY_GAP.of(theme);
}

Extent Keyboard::measure(int width)
{
    const Metrics &m = theme().metrics;
    if (width == NATURAL) {
        width = m.tiny ? m.width - 2 : m.round ? sizes::KEYS_WIDTH_ROUND.of(theme()) : LV_MIN(m.column(), sizes::KEYS_WIDTH.of(theme()));
    }
    place(width);
    int bottom = 0;
    for (const Placed &one : _keys) {
        bottom = LV_MAX(bottom, one.box.bottom());
    }
    return {width, bottom};
}

void Keyboard::place(int width)
{
    const Theme &t = theme();
    const int gap = key_gap(t), high = key_high(t);
    const float each = LV_MIN(static_cast<float>(width + gap) / static_cast<float>(keys_across(_options.layout, shape())), static_cast<float>(t.px(100) + gap));
    _keys.clear();
    int y = 0;
    for (KeyRow &row : keys_of(_options.layout, _page, shape())) {
        float all = 0;
        for (const KeyCap &key : row.keys) {
            all += key.width;
        }
        // The last row is where a round screen gets narrower
        const float unit = row.low && t.metrics.round ? LV_MIN(each, static_cast<float>(width) * 0.78f / all) : each;
        float x = (static_cast<float>(width + gap) - all * unit) / 2;
        for (KeyCap &key : row.keys) {
            const int left = to_whole(x), right = to_whole(x + key.width * unit);
            _keys.push_back({std::move(key), {left, y, right - left - gap, high}});
            x += _keys.back().key.width * unit;
        }
        y += high + gap;
    }
}

Box Keyboard::stop_box(int stop) const
{
    return stop >= 0 && stop < stops() ? _keys[static_cast<size_t>(stop)].box : Box{};
}

int Keyboard::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(16));
}

void Keyboard::show(KeyPage page)
{
    if (page == _page || !has_pages(_options.layout)) {
        return;
    }
    const bool on = stage()->focused() == this;
    _page = page;
    resize();
    said();
    for (int i = 0; i < stops() && on; i++) {           // The dial stays on the key that did it
        if (_keys[static_cast<size_t>(i)].key.does == KeyCap::Does::Page) {
            take_dial(i);
        }
    }
}

void Keyboard::set_shift(bool on)
{
    _shift = on ? Shift::Once : Shift::Off;
    invalidate();
    said();
}

std::string Keyboard::typed_by(const KeyCap &key) const
{
    return shifted() ? letters::upper(key.text) : key.text;
}

void Keyboard::activate(int stop)
{
    if (stop < 0 || stop >= stops()) {
        return;
    }
    const KeyCap key = _keys[static_cast<size_t>(stop)].key;
    switch (key.does) {
    case KeyCap::Does::Type: {
        const std::string letter = typed_by(key);
        if (_shift == Shift::Once) {
            set_shift(false);
        }
        call(_options.on_key, letter);
        break;
    }
    case KeyCap::Does::Shift:
        _shift = _shift == Shift::Off ? Shift::Once : _shift == Shift::Once ? Shift::Caps : Shift::Off;
        invalidate();
        said();
        break;
    case KeyCap::Does::Delete:
        call(_options.on_key, "delete");
        break;
    case KeyCap::Does::Page:
        show(page_after(_page));
        break;
    case KeyCap::Does::Done:
        call(_options.on_done);
        break;
    }
}

static std::string page_name(KeyPage page, bool brief)
{
    return word(page == KeyPage::Letters ? (brief ? "key_letters" : "page_letters") : page == KeyPage::Numbers ? (brief ? "key_numbers" : "page_numbers") : brief ? "key_signs" : "page_signs");
}

void Keyboard::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    for (int i = 0; i < stops(); i++) {
        const KeyCap &key = _keys[static_cast<size_t>(i)].key;
        const Box box = stop_box(i);
        const bool letter = key.does == KeyCap::Does::Type, on = key.does == KeyCap::Does::Shift && shifted();
        const bool pressed = pressed_stop() == i && (state() & PRESSED);
        const Variant variant = key.does == KeyCap::Does::Done || on ? Variant::Solid : tiny ? Variant::Ghost : letter ? (bit ? Variant::Outline : Variant::Soft) : bit ? Variant::Outline : Variant::Ghost;
        Look look = control_look(t, variant, key.does == KeyCap::Does::Done ? Tone::Primary : Tone::Neutral, pressed ? PRESSED : 0, behind());
        look.deep = false;
        const Box in = p.box(box, stop_radius(i), look);
        const int icon = tiny ? 9 : t.icon(Size::Small);
        if (letter && key.text == " ") {
            p.rect({in.x + in.w / 4, in.cy() + in.h / 6, in.w / 2, tiny ? 1 : t.px(3)}, 0, look.ink);
        } else if (letter) {
            p.text(t.body(), typed_by(key), in, Align::Center, look.ink);
        } else if (key.does == KeyCap::Does::Page) {
            p.text(t.fonts.small, page_name(page_after(_page), true), in, Align::Center, look.ink);
        } else if (tiny) {
            p.text(t.fonts.small, key.does == KeyCap::Does::Done ? word("key_done") : key.does == KeyCap::Does::Delete ? "<" : "^", in, Align::Center, look.ink);
        } else {
            p.icon(key.does == KeyCap::Does::Done ? icons::check : key.does == KeyCap::Does::Delete ? icons::backspace : icons::chevron_up, in.cx(), in.cy(), icon, look.ink);
        }
        if (key.does == KeyCap::Does::Shift && caps()) {
            const int wide = tiny ? 7 : t.px(20);
            p.rect({in.cx() - wide / 2, in.bottom() - (tiny ? 2 : t.px(8)), wide, tiny ? 1 : t.px(3)}, 0, look.ink);
        }
    }
}

std::string Keyboard::id_of(const KeyCap &key) const
{
    static const char *const names[] = {"", "shift", "delete", "page", "done"};
    return key.does != KeyCap::Does::Type ? names[static_cast<int>(key.does)] : key.text == " " ? "space" : typed_by(key);
}

void Keyboard::describe(std::vector<Affordance> &to) const
{
    if (_options.secret) {
        return;
    }
    Affordance one = about(Kind::List);
    one.label = one.label.empty() ? word("keyboard") : one.label;
    for (const Placed &placed : _keys) {
        const std::string id = id_of(placed.key);
        const char *const name = id == "space" ? "space" : placed.key.does == KeyCap::Does::Shift ? (caps() ? "capitals_on" : shifted() ? "shift_on" : "shift") : placed.key.does == KeyCap::Does::Delete ? "delete" :
                                 placed.key.does == KeyCap::Does::Done ? "done" : nullptr;
        one.items.push_back({id, placed.key.does == KeyCap::Does::Page ? page_name(page_after(_page), false) : name ? word(name) : id});
    }
    one.total = stops();
    one.focused = focused_stop();
    to.push_back(std::move(one));
}

// Its keys by their ids, and any letter that it has, on whichever page
Result Keyboard::perform(const std::string &, const Operation &operation)
{
    const int now = LV_MAX(0, focused_stop());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = moved_by(now, operation, stops());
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
    for (int i = 0; i < stops(); i++) {
        if (operation.option.empty() ? i == focused_stop() : id_of(_keys[static_cast<size_t>(i)].key) == operation.option) {
            activate(i);
            return Result::Done;
        }
    }
    if (!has_key(_options.layout, operation.option)) {
        return Result::UnknownOption;
    }
    call(_options.on_key, operation.option);
    return Result::Done;
}

Ref<Keyboard> keyboard(lv_obj_t *parent, KeyboardOptions options)
{
    return make_with<Keyboard>(parent, std::move(options));
}

// --- What is typed, above the keys --------------------------------------------------------------------------------

static constexpr uint32_t BLINK_MS = 800;

static void paint_eye(Painter &p, Box box, bool shows, uint32_t ink)
{
    const Theme &t = p.theme;
    const int size = t.metrics.tiny ? 9 : t.icon(Size::Small), half = size * 2 / 5;
    p.icon(icons::eye, box.cx(), box.cy(), size, ink);
    if (!shows) {               // Struck out
        p.line(box.cx() - half, box.cy() + half, box.cx() + half, box.cy() - half, t.metrics.tiny ? 1 : LV_MAX(2, t.stroke()), ink);
    }
}

// The text with a caret. A press holds the caret, and turning moves it; a tap puts it there.
class TypedLine final : public Component {
public:
    TypedLine(lv_obj_t *parent, Component &on, Typing &typing, Ref<Sheet> sheet, int caret)
        : Component(parent, on.id() + "-text", {}), _on(&on), _typing(typing), _sheet(sheet), _caret(caret)
    {
        set_width(theme().metrics.tiny ? theme().metrics.width - 4 : theme().metrics.round ? theme().px(330) : FILL);
        set_touchable(true);
    }

    void key(const std::string &key)
    {
        if (!there()) {
            return;
        }
        const Ref<TypedLine> self(this);
        const Busy busy(*this);
        _refused = false;
        _typing.take_key(key, _caret);              // May delete anything
        if (self) {
            self->moved();
            if (there() && _typing.typed_ends(_caret)) {
                done();
            }
        }
    }

    void done()
    {
        const Busy busy(*this);
        if (there() && !_typing.typed_fine()) {
            _refused = true;                        // It says why
            invalidate();
            return;
        }
        const Ref<Component> on = _on;
        Typing &typing = _typing;
        if (_sheet) {
            _sheet->close();
        }
        if (on && on->can_be_used()) {
            typing.take_done();
        }
    }

    int stops() const override { return !_on ? 0 : _typing.typed_hides() ? 2 : 1; }
    bool holds() const override { return !(stage()->focused() == this && stage()->focused_stop() == 1); }
    bool there() const { return _on && _on->can_be_used(); }    // Or nothing is typed into it any more
    bool lets_go_by_itself() const override { return false; }
    Box stop_box(int stop) const override { return stop ? eye() : line(); }
    void turned(int steps) override
    {
        _caret = LV_CLAMP(0, _caret + LV_CLAMP(-10000, steps, 10000), count());
        moved();
    }
    void activate(int) override
    {
        if (there()) {
            _typing.show_typed(!_typing.typed_shown());
        }
        invalidate();
    }

    void describe(std::vector<Affordance> &to) const override
    {
        if (_on && !_typing.typed_secret()) {
            Affordance one = about(Kind::Action);
            const std::string text = _typing.typed();
            one.label = word("label_and_value", {{"label", _typing.typed_called()}, {"value", text.empty() ? word("not_set") : text}});
            to.push_back(std::move(one));
        }
    }

protected:
    ~TypedLine() override
    {
        if (_timer) {
            lv_timer_delete(_timer);
        }
    }

    Extent measure(int width) override { return {width, head() + sizes::TYPED_LINE.of(theme())}; }
    int stop_radius(int) const override { return LV_MIN(theme().control_radius(line().h), theme().px(14)); }

    void restyled() override
    {
        const bool blinks = theme().normal() > 0;       // Not where nothing moves
        if (blinks && !_timer) {
            _timer = lv_timer_create([](lv_timer_t *timer) {
                auto *self = static_cast<TypedLine *>(lv_timer_get_user_data(timer));
                self->_dark = !self->_dark;
                self->invalidate();
            }, BLINK_MS, this);
        } else if (!blinks && _timer) {
            lv_timer_delete(_timer);
            _timer = nullptr;
            _dark = false;
        }
    }

    void paint(Painter &p) override
    {
        if (!_on) {
            return;
        }
        const Theme &t = theme();
        const Colors &colors = t.colors();
        const bool tiny = t.metrics.tiny;
        const int line_wide = tiny ? 1 : t.px(3);
        if (const int high = head()) {
            const std::string name = _typing.typed_name(), note = _refused && _typing.typed_note().empty() ? reason_words("not_valid") : _typing.typed_note();
            const uint32_t danger = readable(colors.danger.color, behind());
            const int inset = tiny ? 0 : t.px(t.metrics.round ? 30 : 4), room = bounds().w - 2 * inset, icon = _refused ? t.icon(Size::Small) : 0;
            const int wide = LV_MIN(text_width(t.fonts.small, note), room - icon), words = LV_MIN(text_width(t.fonts.small, name), room - wide - icon);
            const bool alone = note.empty() && !icon;
            p.text(t.fonts.small, name, {inset, 0, alone ? room : words, high}, alone && t.metrics.round ? Align::Center : Align::Left, readable(colors.muted, behind()));
            p.text(t.fonts.small, note, {inset + room - wide - icon, 0, wide, high}, Align::Right, _refused ? danger : readable(colors.muted, behind()));
            if (icon) {
                p.icon(icons::warning, inset + room - icon / 2, high / 2, icon - t.px(4), danger);
            }
        }
        Look look = control_look(t, t.skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, behind());
        look.deep = false;
        const Box box = line();
        p.box(box, stop_radius(0), look);
        const uint32_t ground = look.filled ? look.fill : behind();
        if (_refused) {
            p.frame(box, stop_radius(0), readable(colors.danger.color, ground, 3), tiny ? 1 : 2 * t.stroke());
        }
        if (_typing.typed_hides()) {
            paint_eye(p, eye(), _typing.typed_shown(), look.ink);
        }
        // From the first letter to the last one that are whole
        const std::string text = _typing.typed();
        const std::vector<int> at = places(text);
        const Box in = inside();
        const int by = scrolled(at);
        size_t first = 0, last = at.size() - 1;
        while (first < last && at[first] < by) {
            first++;
        }
        while (last > first && at[last] > by + in.w) {
            last--;
        }
        const size_t from = letters::place(text, static_cast<int>(first)), to = letters::place(text, static_cast<int>(last));
        p.text(t.body(), text.substr(from, to - from), {in.x + at[first] - by, in.y, at[last] - at[first] + line_wide, in.h}, Align::Left, look.ink);
        if (!_dark || held()) {
            p.rect({in.x + at[static_cast<size_t>(shown_caret())] - by - line_wide / 2, in.cy() - t.body().cap * 3 / 4 - (tiny ? 1 : 0), line_wide, t.body().cap * 3 / 2 + (tiny ? 2 : 0)}, 0, readable(colors.focus, ground, 3));
        }
    }

    void tapped(int x, int y) override
    {
        if (stops() > 1 && eye().contains(x, y)) {
            if (take_dial(1)) {
                activate(1);
            }
            return;
        }
        if (!_on || !line().contains(x, y)) {
            return;             // Beside it is still the sheet
        }
        const std::vector<int> at = places(_typing.typed());
        const int here = x - inside().x + scrolled(at);
        _caret = 0;
        while (_caret + 1 < static_cast<int>(at.size()) && here > (at[static_cast<size_t>(_caret)] + at[static_cast<size_t>(_caret) + 1]) / 2) {
            _caret++;
        }
        moved();
    }

    Result perform(const std::string &, const Operation &operation) override
    {
        if (operation.op != Op::Set && operation.op != Op::Invoke) {
            return Result::Unsupported;
        }
        if (operation.op == Op::Invoke && operation.option.empty()) {
            stage()->turn_to(this, 0);
            return Result::Done;
        }
        const Ref<TypedLine> self(this);
        if (!_on || !_typing.take_typed(operation.option)) {
            return Result::BadArguments;
        }
        if (self) {
            _refused = false;
            _caret = count();
            moved();
        }
        return Result::Done;
    }

private:
    int count() const { return letters::count(_typing.typed()); }
    int shown_caret() const { return LV_CLAMP(0, _caret, count()); }
    int head() const { return sizes::TYPED_HEAD.of(theme()); }
    Box eye() const
    {
        const Box box = line();
        const int wide = theme().metrics.tiny ? 12 : theme().px(46);
        return {box.right() - wide, box.y, wide, box.h};
    }
    Box line() const { return {0, head(), bounds().w, bounds().h - head()}; }
    Box inside() const
    {
        Box box = line().inset(theme().metrics.tiny ? 3 : theme().px(16), 0);
        box.w -= _typing.typed_hides() ? eye().w - (theme().metrics.tiny ? 3 : theme().px(8)) : 0;
        return box;
    }
    void moved()
    {
        _dark = false;
        if (_timer) {
            lv_timer_reset(_timer);
        }
        invalidate();
        if (!_on || !_typing.typed_secret()) {      // Or the letters could be counted
            changed();
        }
    }

    // Where each letter begins, and the end
    std::vector<int> places(const std::string &text) const
    {
        const Face &face = theme().body();
        std::vector<int> at = {0};
        for (size_t from = 0; from < text.size();) {
            const uint32_t letter = next_letter(text.data(), text.size(), from);
            size_t ahead = from;
            const uint32_t next = from < text.size() ? next_letter(text.data(), text.size(), ahead) : 0;
            at.push_back(at.back() + lv_font_get_glyph_width(face.font, letter, next));
        }
        return at;
    }

    int scrolled(const std::vector<int> &at) const
    {
        const int room = inside().w;
        return LV_CLAMP(0, at[static_cast<size_t>(LV_MIN(shown_caret(), static_cast<int>(at.size()) - 1))] - room / 2, LV_MAX(0, at.back() - room));
    }

    Ref<Component> _on;
    Typing &_typing;                // Only while `_on` is there
    Ref<Sheet> _sheet;
    int _caret;
    bool _refused = false, _dark = false;
    lv_timer_t *_timer = nullptr;   // The caret blinks. Nothing else goes by it
};

Ref<Sheet> open_keyboard(Component &on, Typing &typing, KeyLayout layout, int caret, KeyPage page)
{
    Stage &stage = *on.stage();
    SheetOptions about;
    about.id = on.id() + "-keys";
    about.height = stage.theme().metrics.height;
    about.centered = true;
    const Ref<Component> still(&on);
    const Ref<Sheet> over = sheet(stage, about);
    if (!over || !still) {
        return over;                // What it covers has let go, and that took one of them away
    }
    const Ref<TypedLine> line = make<TypedLine>(over->content(), on, typing, over, caret);
    KeyboardOptions options;
    options.id = on.id() + "-keyboard";
    options.layout = layout;
    options.page = page;
    options.secret = typing.typed_secret();
    options.on_key = [line](const std::string &key) {
        if (line) {
            line->key(key);
        }
    };
    options.on_done = [line] {
        if (line) {
            line->done();
        }
    };
    const Ref<Keyboard> keys = keyboard(over->content(), std::move(options));
    over->opened_by(on);
    stage.focus(keys.get(), 0);
    return over;
}

// --- LetterField --------------------------------------------------------------------------------------------------

LetterField::LetterField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, KeyLayout layout, int most)
    : Field(parent, std::move(id), std::move(label), what, width), _layout(layout), _most(most > 0 ? most : 255)
{
}

void LetterField::keep(std::string text)
{
    std::swap(_text, text);
    if (typed_secret()) {
        letters::wipe(text);
    }
}

// Of a secret others hear whether it is there and why it won't do, and nothing else: not even that a letter came
void LetterField::replace(std::string text)
{
    const bool secret = typed_secret(), empty = _text.empty(), knew = known();
    const std::string why = secret ? why_not().id : std::string();
    answered(text != _text || !knew);
    keep(std::move(text));
    has_one();
    invalidate();
    if (!secret || !knew || empty != _text.empty() || why != why_not().id) {
        changed();
    } else {
        forgive();
    }
}

bool LetterField::set_text(const std::string &text)
{
    std::string to = normal(text);
    if (why_not(to)) {
        if (typed_secret()) {
            letters::wipe(to);
        }
        return false;
    }
    replace(std::move(to));
    return true;
}

void LetterField::begin_with(const std::string &text)
{
    keep(letters::is_text(text) ? letters::first(text, _most) : std::string());
}

void LetterField::hold_value(const std::string &text)
{
    std::string to = normal(text);
    replace(letters::is_text(to) ? letters::first(to, _most) : std::string());
    if (typed_secret()) {
        letters::wipe(to);
    }
    set_outside();
}

void LetterField::enter(const std::string &letter)
{
    if (!can_type() || (letter != "delete" && letters::count(letter) != 1)) {
        return;
    }
    forgive();
    const Ref<LetterField> self(this);
    const Busy busy(*this);
    const ByHand hand(*this);
    int caret = stage()->focused() == this && !on_none() ? stage()->focused_stop() : letters::count(_text);
    take_key(letter, caret);
    if (self) {
        take_dial(LV_CLAMP(0, caret, letter_places() - 1));
    }
}

bool LetterField::enter_key()
{
    if (!can_type() || letter_on() < 0) {
        return false;
    }
    const Ref<LetterField> self(this);
    const Busy busy(*this);
    if (is_valid()) {
        say_done();
        if (self && held()) {
            stage()->let_go();
        }
    }
    return true;
}

void LetterField::paste(const std::string &text)
{
    std::string all = without_spaces(text);
    if (!can_type() || all.empty()) {
        return;
    }
    const Ref<LetterField> self(this);
    const Busy busy(*this);
    const bool here = stage()->focused() == this && !on_none();
    const int count = letters::count(_text), caret = here ? LV_CLAMP(0, stage()->focused_stop(), count) : count;
    std::string raw = letters::is_text(all) ? letters::insert(_text, caret, all) : all, to = normal(raw);
    if (typed_secret()) {
        letters::wipe(raw);
    }
    const int more = letters::count(all);
    const Reason why = why_not(to);
    if (typed_secret()) {
        letters::wipe(all);
    }
    if (why) {
        if (typed_secret()) {
            letters::wipe(to);
        }
        refuse(why);
        return;
    }
    const ByHand hand(*this);
    replace(std::move(to));
    edited();
    if (self) {
        forgive();
        take_dial(LV_CLAMP(0, caret + more, letter_places() - 1), here && held());
    }
}

bool LetterField::take(const std::string &text)
{
    return take_typed(text);
}

bool LetterField::take_typed(const std::string &text)
{
    const ByHand hand(*this);
    std::string before = _text;
    const bool knew = known(), fine = set_text(text), other = _text != before || !knew;
    if (typed_secret()) {
        letters::wipe(before);
    }
    if (fine && other) {
        edited();
    }
    return fine;
}

void LetterField::take_key(const std::string &key, int &caret)
{
    const ByHand hand(*this);
    const int count = letters::count(_text);
    caret = LV_CLAMP(0, caret, count);
    if (key == "delete") {
        if (caret == 0) {
            return;
        }
        replace(letters::remove(_text, --caret));
    } else {
        if (count >= _most || !letters::is_text(key)) {
            return;
        }
        replace(letters::insert(_text, caret++, normal(key)));
    }
    edited();
}

void LetterField::change(int part, int steps, int)
{
    std::string to = letters::turned(_text, part, steps, wheel(), _most);
    if (to != _text) {
        replace(std::move(to));
        edited();
    }
}

bool LetterField::next_part()
{
    if (finishes() && letter_on() >= letters::count(_text) && is_valid()) {
        finished();
    }
    return false;
}

static std::string dot_of(const Face &face)
{
    static const char *const bullet = "\xE2\x80\xA2";
    lv_font_glyph_dsc_t glyph = {};
    return lv_font_get_glyph_dsc(face.font, &glyph, 0x2022, 0) && !glyph.is_placeholder ? bullet : "*";
}

std::string LetterField::shown() const
{
    if (!hides()) {
        return _text;
    }
    std::string dots;
    const std::string dot = dot_of(theme().body());
    for (int i = letters::count(_text); i > 0; i--) {
        dots += dot;
    }
    return dots;
}

int LetterField::in_view() const
{
    return bounds().w / LV_MAX(2, theme().px(6)) + 8;
}

std::vector<Field::Piece> LetterField::pieces(bool) const
{
    const int on = letter_on(), count = letters::count(_text);
    if (on < 0) {                       // Only text
        return {{_text.empty() ? blank() : shown(), 0, letter_places(), 0, false, _text.empty()}};
    }
    std::vector<Piece> all;             // The dial needs room around the letter that it is on
    size_t at = letters::place(_text, LV_MAX(0, on - in_view()));
    const std::string dot = hides() ? dot_of(theme().body()) : std::string();
    for (int i = LV_MAX(0, on - in_view()); i < LV_MIN(letter_places(), on + in_view()); i++) {
        const bool free = i >= count;
        const size_t next = letters::place(_text.substr(LV_MIN(at, _text.size()), 4), 1);
        const std::string letter = free ? std::string() : _text.substr(at, next);
        at += next;
        // What is held has to be seen to be chosen
        all.push_back({free ? "_" : !hides() || (i == on && held()) ? letter : dot, i, 1, 0, false, free, i == on ? 13 : 1});
    }
    return all;
}

Box LetterField::stop_box(int stop) const
{
    const int on = letter_on();
    return on >= 0 && LV_ABS(stop - on) > in_view() ? Box{} : Field::stop_box(stop);
}

void LetterField::type(int caret)
{
    const Busy busy(*this);
    if (!_sheet && take_dial(0)) {
        _sheet = open_keyboard(*this, *this, _layout, caret < 0 ? letters::count(_text) : caret, first_page());
        if (!_sheet) {
            return;
        }
        _sheet->on_closed([self = Ref<LetterField>(this)] {
            if (self) {
                self->keys_closed();
            }
        });
    }
}

void LetterField::tapped(int x, int y)
{
    if (!enabled() || held() || theme().metrics.input == Input::DialOnly) {
        Field::tapped(x, y);
        return;
    }
    if (tapped_none(x, y)) {
        return;
    }
    // On its box, and on which letter
    const Box box = stop_box(LV_MAX(0, letter_on()));
    if (y < box.y - theme().px(8)) {
        stage()->tapped_beside();
        return;
    }
    const int count = letters::count(_text);
    int at = count;
    if (letter_on() >= 0) {
        for (int i = 0; i < count; i++) {
            const Box letter = stop_box(i);
            if (letter.w > 0 && x < letter.cx()) {
                at = i;
                break;
            }
        }
    } else {
        const Face &face = theme().body();
        const std::string text = shown();
        int left = LV_MAX(box.x, box.cx() - text_width(face, text) / 2), i = 0;
        for (size_t from = 0; from < text.size(); i++) {
            const uint32_t letter = next_letter(text.data(), text.size(), from);
            const int wide = lv_font_get_glyph_width(face.font, letter, 0);
            if (x < left + wide / 2) {
                at = i;
                break;
            }
            left += wide;
        }
    }
    type(at);
}

// --- TextField ----------------------------------------------------------------------------------------------------

static Reason why_not_text(const std::string &text, int most, bool may_be_empty, const Validate &validate = {})
{
    if (text.empty() && !may_be_empty) {
        return because("required");
    }
    if (!letters::is_text(text)) {
        return because("not_text");
    }
    if (letters::count(text) > most) {
        return because("too_long");
    }
    const Verdict verdict = validate ? validate(text) : Verdict{};
    if (verdict.valid) {
        return {};
    }
    const std::string id = verdict.id.empty() ? "not_valid" : verdict.id;
    return {id, verdict.why.empty() ? reason_words(id) : verdict.why};
}

TextField::TextField(lv_obj_t *parent, TextFieldOptions options)
    : LetterField(parent, options.id, options.label, "text", options.width, options.kind, options.max_length), _options(std::move(options))
{
    begins(_options.value.has_value(), false);
    begin_with(_options.value.value_or(""));
}

Reason TextField::why_not(const std::string &text) const
{
    return text.empty() && allows_empty().value_or(false) ? no_value() : why_not_text(text, _most, may_be_empty(), _options.validate);
}

Ref<TextField> text_field(lv_obj_t *parent, TextFieldOptions options)
{
    return make_field<TextField>(parent, std::move(options));
}

// --- SecretField --------------------------------------------------------------------------------------------------

SecretField::SecretField(lv_obj_t *parent, SecretFieldOptions options)
    : LetterField(parent, options.id, options.label, "password", options.width, options.kind, options.max_length), _options(std::move(options))
{
    begins(_options.value.has_value(), false);
    if (_options.value) {
        begin_with(*_options.value);
        letters::wipe(*_options.value);
    }
}

SecretField::~SecretField()
{
    letters::wipe(_text);
}

bool SecretField::set_value(const std::string &text)
{
    const bool fine = set_text(text);
    if (fine) {
        set_outside();
    }
    return fine;
}

void SecretField::left()
{
    LetterField::left();
    show(false);
}

std::string SecretField::now_words() const
{
    return reason_words("changed_elsewhere_unsaid");
}

Reason SecretField::why_not(const std::string &text) const
{
    return text.empty() && allows_empty().value_or(false) ? no_value() : why_not_text(text, _most, may_be_empty(), _options.validate);
}

void SecretField::show(bool shows)
{
    if (shows != _shows) {
        _shows = shows;
        invalidate();
    }
}

int SecretField::beyond() const
{
    return theme().metrics.tiny ? 13 : theme().px(48);
}

void SecretField::paint_beyond(Painter &p, Box box, uint32_t ground)
{
    if (known()) {
        paint_eye(p, box, _shows, readable(theme().colors().muted, ground));
    }
}

void SecretField::tapped(int x, int y)
{
    if (enabled() && known() && beyond_box().contains(x, y)) {
        if (take_dial(letter_places())) {
            activate(0);
        }
        return;
    }
    LetterField::tapped(x, y);
}

void SecretField::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.label = word("label_and_value", {{"label", called()}, {"value", word(!known() ? "not_known" : _text.empty() ? "not_set" : "set")}});
    say(one);
    one.now.clear();            // It is as secret as the text
    to.push_back(std::move(one));
}

Result SecretField::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Invoke || !operation.option.empty() || operation.none) {
        return Result::Unsupported;
    }
    stage()->turn_to(this, 0);
    return Result::Done;
}

Ref<SecretField> secret_field(lv_obj_t *parent, SecretFieldOptions options)
{
    return make_field<SecretField>(parent, std::move(options));
}

// --- UnseenField --------------------------------------------------------------------------------------------------

UnseenField::UnseenField(lv_obj_t *parent, UnseenFieldOptions options)
    : LetterField(parent, options.id, options.label, "text", options.width, options.kind, options.max_length), _options(std::move(options)), _entered(_options.entered), _mark(_options.mark)
{
    begin_with(_options.value);
    letters::wipe(_options.value);
    has_one();
    begun_or_not();
}

UnseenField::~UnseenField()
{
    letters::wipe(_text);
}

Reason UnseenField::why_not(const std::string &text) const
{
    return text.empty() ? no_value() : why_not_text(text, _most, may_be_empty(), _options.validate);
}

bool UnseenField::set_value(const std::string &text)
{
    const bool fine = text.empty() || !why_not(text);       // Nothing typed is always fine: what there is stays
    if (fine) {
        replace(text);
        begun_or_not();
    }
    return fine;
}

void UnseenField::begun_or_not()
{
    if (!_text.empty() && !_typing_one) {
        _began = _from = _mark;
        _told = false;
    }
    _typing_one = !_text.empty();
    say_another();
}

// It stands below the box until what is typed here is gone, or has taken its place
void UnseenField::say_another()
{
    const bool another = _typing_one && _began != _mark;
    if (another != _says_another) {
        _says_another = another;
        set_now(another ? word("not_known") : _options.now);        // Any text: now_words() has the words
    }
}

std::string UnseenField::now_words() const
{
    return reason_words("another_by_now");
}

void UnseenField::set_entered(std::optional<bool> entered)
{
    if (entered != _entered) {
        _entered = entered;
        has_one();
        resize();
        changed();
    }
}

void UnseenField::set_mark(std::string mark)
{
    if (mark == _mark) {
        return;
    }
    _mark = std::move(mark);
    if (_told) {                    // What it was refused for: they know of that one by now
        _from = _mark;
        _told = false;
    }
    say_another();
}

void UnseenField::was_taken(std::string mark)
{
    _entered = true;
    replace({});
    _mark = std::move(mark);
    begun_or_not();
}

void UnseenField::clear()
{
    if (can_have_none()) {
        _entered = false;
        replace({});
        begun_or_not();
    }
}

void UnseenField::edited()
{
    begun_or_not();
    call_secretly(_options.on_change, _text);
}

// Nothing was typed: then nothing is given, and what is there stays
void UnseenField::finished()
{
    if (!_text.empty()) {
        tell(_text);
    }
}

void UnseenField::tell(const std::string &text)
{
    const std::string from = _typing_one ? _from : _mark;
    _from = _mark;                  // The same press again means the one that is said to be there by now
    _told = true;
    _entered = !text.empty();
    has_one();
    changed();
    call(_options.on_done, text, from, !text.empty());
}

bool UnseenField::take(const std::string &text)
{
    if (!text.empty()) {
        return LetterField::take(text);
    }
    if (!may_be_empty()) {
        return false;
    }
    const Ref<UnseenField> self(this);
    const std::string from = _typing_one ? _from : _mark;
    const bool typed = !_text.empty();
    _entered = false;
    replace({});
    resize();
    begun_or_not();
    if (typed) {
        call(_options.on_change, std::string());
    }
    if (self && !has_answered()) {
        call(_options.on_done, std::string(), from, false);
    }
    return true;
}

std::string UnseenField::blank() const
{
    return _entered == true ? word("entered") : _options.placeholder.empty() ? "_" : _options.placeholder;
}

std::vector<Field::Piece> UnseenField::pieces(bool open) const
{
    std::vector<Piece> all = LetterField::pieces(open);
    if (_text.empty() && _entered == true && letter_on() < 0) {
        all[0].faint = false;                   // It isn't empty
    }
    return all;
}

std::string UnseenField::aside_words() const
{
    if (const Reason refused = this->refused()) {
        return refused.words;
    }
    const Reason why = why_not();
    return why ? why.words : on_none() || (is_empty() && allows_empty().value_or(false)) ? word("none") : std::string();
}

int UnseenField::beyond() const
{
    return theme().metrics.tiny ? 13 : theme().px(48);
}

// Where secret_field has its eye. There is nothing here to look at, and nothing to press
void UnseenField::paint_beyond(Painter &p, Box box, uint32_t ground)
{
    if (_text.empty() && _entered == true) {
        p.icon(icons::lock, box.cx(), box.cy(), theme().metrics.tiny ? 9 : theme().icon(Size::Small), readable(theme().colors().muted, ground));
    }
}

void UnseenField::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.label = word("label_and_value", {{"label", called()}, {"value", word(!_entered ? "not_known" : *_entered ? "entered" : "not_set")}});
    say(one);
    one.now.clear();
    to.push_back(std::move(one));
}

Result UnseenField::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Invoke || !operation.option.empty() || operation.none) {
        return Result::Unsupported;
    }
    stage()->turn_to(this, 0);
    return Result::Done;
}

Ref<UnseenField> unseen_field(lv_obj_t *parent, UnseenFieldOptions options)
{
    return make_field<UnseenField>(parent, std::move(options));
}

// --- SearchField --------------------------------------------------------------------------------------------------

SearchField::SearchField(lv_obj_t *parent, SearchFieldOptions options)
    : LetterField(parent, options.id, options.label, "search", options.width, KeyLayout::Text, options.max_length), _options(std::move(options))
{
    begins(_options.value.has_value(), false);
    begin_with(_options.value.value_or(""));
    narrow();
}

Reason SearchField::why_not(const std::string &text) const
{
    return why_not_text(text, _most, may_be_empty());
}

void SearchField::narrow()
{
    if (!_options.list) {
        return;
    }
    if (_text.empty()) {
        _options.list->show_only({});
    } else {
        _options.list->show_only([wanted = _text](const ListItem &one) { return letters::found(one.label + " " + one.detail, wanted); });
    }
}

bool SearchField::set_value(const std::string &text)
{
    if (!set_text(text)) {
        return false;
    }
    narrow();
    return true;
}

void SearchField::hold_value(const std::string &text)
{
    LetterField::hold_value(text);
    narrow();
}

void SearchField::edited()
{
    narrow();
    call(_options.on_change, _text);
}

std::string SearchField::blank() const
{
    return _options.placeholder.empty() ? "_" : _options.placeholder == SearchFieldOptions().placeholder ? word("search") : _options.placeholder;
}

std::string SearchField::note() const
{
    return _options.list && !_text.empty() ? word("found", {{"n", std::to_string(_options.list->count())}}) : "";
}

int SearchField::aside() const
{
    return theme().metrics.tiny ? 11 : theme().px(44);
}

void SearchField::paint_aside(Painter &p, Box box, uint32_t ground)
{
    p.icon(icons::search, box.cx(), box.cy(), theme().metrics.tiny ? 9 : theme().icon(Size::Small), readable(theme().colors().muted, ground));
}

Ref<SearchField> search_field(lv_obj_t *parent, SearchFieldOptions options)
{
    return make_field<SearchField>(parent, std::move(options));
}

// --- CodeField ----------------------------------------------------------------------------------------------------

CodeField::CodeField(lv_obj_t *parent, CodeFieldOptions options) : Field(parent, options.id, options.label, "code", options.width), _options(std::move(options))
{
    _options.digits = LV_CLAMP(1, _options.digits, 12);
    _boxes.assign(static_cast<size_t>(_options.digits), ' ');
    hold_value(_options.value.value_or(""));
    begins(_options.value.has_value(), false);
}

std::string CodeField::entered() const
{
    std::string text = _boxes.substr(0, _boxes.find_last_not_of(' ') + 1);
    std::replace(text.begin(), text.end(), ' ', '-');
    return text;
}

void CodeField::hold_value(const std::string &text)
{
    std::string boxes = _options.letters ? letters::upper(text) : text;
    std::replace(boxes.begin(), boxes.end(), '-', ' ');
    if (static_cast<int>(boxes.size()) > parts() || boxes.find_first_not_of(wheel() + ' ') != std::string::npos || text.find(' ') != std::string::npos) {
        return;
    }
    boxes.resize(static_cast<size_t>(parts()), ' ');
    if (boxes != _boxes || !known()) {      // The same again leaves what was said about it
        _boxes = boxes;
        has_one();
        answered(true);
        _why.clear();
        invalidate();
        changed();
    }
}

Reason CodeField::why_it_wont() const
{
    if (!_why.empty()) {
        return {"not_right", _why};
    }
    const bool empty = _boxes.find_first_not_of(' ') == std::string::npos;
    return is_full() || (empty && may_be_empty()) ? Reason{} : because(empty ? "required" : "incomplete");
}

Reason CodeField::why_not(const std::string &text) const
{
    const std::string code = _options.letters ? letters::upper(text) : text;
    if (code.find_first_not_of(wheel()) != std::string::npos || static_cast<int>(code.size()) > parts()) {
        return because("not_a_code");
    }
    return code.empty() ? no_value() : static_cast<int>(code.size()) < parts() ? because("incomplete") : Reason{};
}

bool CodeField::set_value(const std::string &text)
{
    const std::string code = _options.letters ? letters::upper(text) : text;
    if (!code.empty() && why_not(text)) {
        return false;
    }
    const std::string before = std::exchange(_boxes, code.empty() ? std::string(static_cast<size_t>(parts()), ' ') : code);
    answered(_boxes != before || !known());
    has_one();
    _why.clear();
    invalidate();
    changed();
    return true;
}

void CodeField::wrong(std::string why)
{
    set_value({});
    _why = why.empty() ? reason_words("not_right") : std::move(why);
}

bool CodeField::take(const std::string &text)
{
    const Ref<CodeField> self(this);
    ask_again();
    if (text.empty()) {                         // None, and only where that was said to be a value
        if (!allows_empty().value_or(false) || !may_be_empty()) {
            return false;
        }
        const bool other = !known() || !is_empty();
        set_value({});
        if (other) {
            call(_options.on_change, std::string(), true);
        }
        if (self && !has_answered()) {
            call(_options.on_done, std::string());
        }
        return true;
    }
    if (!take_typed(text)) {
        return false;
    }
    if (self && !has_answered()) {
        ended();
    }
    return true;
}

bool CodeField::take_typed(const std::string &text)
{
    const std::string before = _boxes;
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (_boxes != before || !knew) {
        call(_options.on_change, entered(), is_full());
    }
    return true;
}

void CodeField::ended()
{
    if (is_full() && !has_answered()) {
        call(_options.on_done, std::string(_boxes));
    }
}

bool CodeField::put(int part, char letter)
{
    char &box = _boxes[static_cast<size_t>(part)];
    if (box == letter) {
        return false;
    }
    box = letter;
    has_one();
    ask_again();
    _why.clear();
    invalidate();
    changed();
    call(_options.on_change, entered(), is_full());
    return true;
}

Field::Typed CodeField::enter_part(int part, const std::string &run)
{
    const std::string letter = _options.letters ? letters::upper(run.substr(run.size() - 1)) : run.substr(run.size() - 1);
    if (wheel().find(letter) == std::string::npos) {
        return Typed::Refused;
    }
    put(part, letter[0]);
    return Typed::Full;
}

// Around, with nothing in it between the last and the first
void CodeField::change(int part, int steps, int)
{
    const std::string all = wheel() + ' ';
    put(part, all[static_cast<size_t>(turned_by(static_cast<int>(all.find(_boxes[static_cast<size_t>(part)])), steps, static_cast<int>(all.size())))]);
}

bool CodeField::next_part()
{
    Field::next_part();
    const int now = dialed();
    if (now + 1 < (known() ? parts() : 1)) {
        go_to(now + 1);
        return true;
    }
    ask_again();                                // Whoever presses on the last one means what is there
    ended();
    return false;
}

std::string CodeField::said() const
{
    std::string text = _boxes;
    std::replace(text.begin(), text.end(), ' ', '-');
    return text.find_first_not_of('-') == std::string::npos ? std::string() : text;
}

std::string CodeField::typed() const
{
    std::string text = _boxes;
    std::replace(text.begin(), text.end(), ' ', '_');
    return text;
}

std::vector<Field::Piece> CodeField::pieces(bool) const
{
    std::vector<Piece> all;
    for (int i = 0; i < parts(); i++) {
        const std::string text = _boxes.substr(static_cast<size_t>(i), 1);
        all.push_back({text == " " ? "" : text, i, 1, 1, _options.letters, false, parts() <= 6 ? 15 : 8});
    }
    return all;
}

void CodeField::take_key(const std::string &key, int &caret)
{
    caret = LV_CLAMP(0, caret, parts());
    std::string letter = _options.letters ? letters::upper(key) : key;
    if (key == "delete") {
        if (caret == 0) {
            return;
        }
        caret--;
        letter = " ";
    } else if (caret >= parts() || letter.size() != 1 || wheel().find(letter) == std::string::npos) {
        return;
    }
    const int at = caret;
    caret += key == "delete" ? 0 : 1;
    put(at, letter[0]);
}

void CodeField::tapped(int x, int y)
{
    if (!enabled() || held() || theme().metrics.input == Input::DialOnly) {
        Field::tapped(x, y);
        return;
    }
    if (tapped_none(x, y)) {
        return;
    }
    for (int i = 0; i < parts() && !_sheet; i++) {
        if (stop_box(i).contains(x, y)) {       // At the first empty one, unless one that is full was meant
            const int empty = static_cast<int>(_boxes.find(' '));
            if (take_dial(0)) {
                _sheet = open_keyboard(*this, *this, _options.letters ? KeyLayout::Text : KeyLayout::Digits, _boxes[static_cast<size_t>(i)] == ' ' ? empty : i, KeyPage::Letters);
            }
            return;
        }
    }
    stage()->tapped_beside();
}

Ref<CodeField> code_field(lv_obj_t *parent, CodeFieldOptions options)
{
    return make_field<CodeField>(parent, std::move(options));
}

// --- HexField -----------------------------------------------------------------------------------------------------

HexField::HexField(lv_obj_t *parent, HexFieldOptions options) : Field(parent, options.id, options.label, "bytes", options.width), _options(std::move(options))
{
    _options.bytes = LV_CLAMP(1, _options.bytes, 32);
    _options.group = LV_MAX(1, _options.group);
    _bytes.assign(static_cast<size_t>(_options.bytes), 0);
    set_value(_options.value.value_or(""));
    begins(_options.value.has_value(), _options.value == "");
}

Reason HexField::why_not(const std::string &text) const
{
    octets::Bytes bytes;
    if (text.empty()) {
        return no_value();
    }
    if (octets::parse(text, _options.bytes, bytes)) {
        return {};
    }
    int digits = 0;
    for (const char letter : text) {
        if (octets::is_digit(letter)) {
            digits++;
        } else if (letter != ':' && letter != '-' && letter != ' ') {
            return because("not_hex");
        }
    }
    return because(digits == 2 * _options.bytes ? "wrong_separators" : "wrong_length");
}

bool HexField::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    if (!octets::parse(text, _options.bytes, _bytes)) {
        return false;
    }
    has_one();
    invalidate();
    changed();
    return true;
}

bool HexField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value());
    }
    return true;
}

void HexField::change(int part, int steps, int place)
{
    uint8_t &byte = _bytes[static_cast<size_t>(part)];
    const int high = byte >> 4, low = byte & 15;
    const int to = place < 0 ? turned_by(byte, steps, 256) : place == 0 ? turned_by(high, steps, 16) << 4 | low : high << 4 | turned_by(low, steps, 16);
    if (to != byte || !has_value()) {
        byte = static_cast<uint8_t>(to);
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value());
    }
}

Field::Typed HexField::enter_part(int part, const std::string &run)
{
    int byte = 0;
    const Typed came = typed_hex(run, 2, byte);
    if (came != Typed::Refused) {
        octets::Bytes to = _bytes;
        to[static_cast<size_t>(part)] = static_cast<uint8_t>(byte);
        take(octets::text(to));
    }
    return came;
}

std::vector<Field::Piece> HexField::pieces(bool) const
{
    std::vector<Piece> all;
    const bool close = !_options.separator || _options.group > 1;       // Then the mark gets room from the others
    const int on = focused_stop() >= 0 && close && _options.bytes > 1 ? dialed() : -1;
    for (int i = 0; i < _options.bytes; i++) {
        if (i && _options.separator && i % _options.group == 0) {
            all.push_back({std::string(1, _options.separator), i, 0});
        }
        all.push_back({has_value() ? octets::text({_bytes[static_cast<size_t>(i)]}) : "--", i, 1, 2, true, false, !close ? -1 : on < 0 ? 5 : i == on ? 13 : 3});
    }
    return all;
}

// The same number in each row, in whole groups if they are marked
int HexField::row_of(int part, int rows) const
{
    const int whole = _options.separator && _options.group > 1 ? _options.group : _options.bytes >= 8 ? 4 : 1;
    const int each = ((_options.bytes + rows - 1) / rows + whole - 1) / whole * whole;
    return LV_MIN(part / each, rows - 1);
}

std::string HexField::note() const
{
    return focused_stop() >= 0 && _options.bytes > 1 ? word("byte_of", {{"n", std::to_string(dialed() + 1)}, {"all", std::to_string(_options.bytes)}}) : "";
}

// While all digits are there, one that is typed takes the place of the next
void HexField::take_key(const std::string &key, int &caret)
{
    const int count = static_cast<int>(_draft.size());
    caret = LV_CLAMP(0, caret, count);
    if (key == "delete") {
        if (caret > 0) {
            _draft.erase(static_cast<size_t>(--caret), 1);
        }
    } else if (key.size() == 1 && octets::is_digit(key[0]) && caret < 2 * _options.bytes) {
        const char digit = key[0] >= 'A' && key[0] <= 'F' ? static_cast<char>(key[0] - 'A' + 'a') : key[0];
        _draft.replace(static_cast<size_t>(caret), count == 2 * _options.bytes ? 1 : 0, 1, digit);
        caret++;
    }
}

bool HexField::take_typed(const std::string &text)
{
    octets::Bytes bytes;
    if (!octets::parse(text, _options.bytes, bytes)) {
        return false;
    }
    _draft = octets::text(bytes);
    return true;
}

void HexField::tapped(int x, int y)
{
    if (!enabled() || held() || theme().metrics.input == Input::DialOnly) {
        Field::tapped(x, y);
        return;
    }
    if (tapped_none(x, y)) {
        return;
    }
    for (int i = 0; i < parts() && !_sheet; i++) {
        if (stop_box(i).contains(x, y)) {
            if (take_dial(i)) {
                _draft = has_value() ? octets::text(_bytes) : std::string();
                _sheet = open_keyboard(*this, *this, KeyLayout::Hex, has_value() ? 2 * i : 0);
            }
            return;
        }
    }
    stage()->tapped_beside();
}

Ref<HexField> hex_field(lv_obj_t *parent, HexFieldOptions options)
{
    return make_field<HexField>(parent, std::move(options));
}

} // namespace arx
