#include "../confirm.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// --- Confirming ---------------------------------------------------------------------------------------------------

Confirming::Confirming(lv_obj_t *parent, std::string id, std::string label, Confirm how, Tone tone, std::function<void()> on_confirm)
    : Component(parent, std::move(id), std::move(label)), _tone(tone), _how(how), _on_confirm(std::move(on_confirm))
{
    set_touchable(true);
}

void Confirming::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.confirm = _how;
    to.push_back(std::move(one));
}

Result Confirming::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Confirm) {
        return Result::Unsupported;             // Also an invoke: who sends that may not know what it is
    }
    if (!operation.option.empty()) {
        return Result::BadArguments;
    }
    confirm();
    return Result::Done;
}

void Confirming::confirm()
{
    forgive();
    take_back();
    call(_on_confirm);
}

void Confirming::refuse(const char *why)
{
    _refused = because(why);
    invalidate();
}

void Confirming::forgive()
{
    if (_refused) {
        _refused = {};
        invalidate();
    }
}

void Confirming::clicked(int stop)
{
    if (stop == 1 && _asks) {
        take_dial(1) ? activate(1) : void();
        return;
    }
    const Ref<Confirming> self(this);
    if (!take_dial(0) || !self) {
        return;
    }
    if (!_asks) {
        _asks = true;
        resize();
    }
    if (take_dial(1) && self) {                 // Whoever doesn't see it hears what it is
        stage()->turn_to(this, 1);
    }
}

void Confirming::take_back()
{
    if (!std::exchange(_asks, false)) {
        return;
    }
    resize();
    stage()->rearranged(*this, [](int) { return 0; });
}

int Confirming::own_height() const
{
    return bounds().h - (_asks ? question_box().h + theme().metrics.gap : 0);
}

Box Confirming::question_box() const
{
    const int high = theme().control(Size::Medium) + edge_height(theme());
    return {0, bounds().h - high, bounds().w, high};
}

Extent Confirming::with_question(Extent own) const
{
    return {own.w, own.h + (_asks ? theme().control(Size::Medium) + edge_height(theme()) + theme().metrics.gap : 0)};
}

void Confirming::paint_question(Painter &p) const
{
    if (!_asks) {
        return;
    }
    const Theme &t = theme();
    const Look look = control_look(t, Variant::Solid, _tone, static_cast<uint8_t>(pressed_stop() == 1 ? state() & PRESSED : 0), behind());
    const Box face = p.box(question_box(), stop_radius(1), look);
    const std::string words = word("confirm_it", {{"label", label().empty() ? word("button") : label()}});
    const int pad = t.metrics.tiny ? 2 : t.px(16);
    p.text(!t.metrics.tiny && text_width(t.fonts.text, words) <= face.w - 2 * pad ? t.fonts.text : t.fonts.small, words, face.inset(pad, 0), Align::Center, look.ink);
}

void Confirming::paint_words(Painter &p, Box box, uint32_t ink)
{
    const Theme &t = theme();
    const std::string words = this->words();
    p.text(!t.metrics.tiny && text_width(t.fonts.text, words) <= box.w ? t.fonts.text : t.fonts.small, words, box, Align::Center, ink);
}

// --- HoldToConfirm ------------------------------------------------------------------------------------------------

HoldToConfirm::HoldToConfirm(lv_obj_t *parent, HoldToConfirmOptions options)
    : Confirming(parent, options.id, options.label, Confirm::Hold, options.tone, options.on_confirm), _options(std::move(options))
{
    set_width(_options.width);
}

HoldToConfirm::~HoldToConfirm()
{
    if (_timer) {
        lv_timer_delete(_timer);
    }
}

static constexpr uint32_t UNSEEN_MS = 50;       // More than that between two looks isn't known to have been held

// Between two moments that somebody saw it was held for as long as lies between them. By looks alone it is what adds up from one to the next
void HoldToConfirm::count(const Stage::Moment &now)
{
    if (now.told) {
        _held = LV_MAX(0, static_cast<int32_t>(now.at - _since));
    } else {
        _held += LV_MIN(now.at - _seen, UNSEEN_MS);
        _seen = now.at;
    }
}

void HoldToConfirm::pushed(bool down)
{
    if (down && !_timer && enabled()) {
        take_back();
        forgive();
        _since = stage()->moment().at;
        _seen = lv_tick_get();
        _held = 0;
        _timer = lv_timer_create([](lv_timer_t *timer) { static_cast<HoldToConfirm *>(lv_timer_get_user_data(timer))->step(); }, 30, this);
        step();
    } else if (!down && _timer) {
        const Ref<HoldToConfirm> self(this);
        const Busy busy(*this);
        if (!stage()->usable(*this)) {
            stop();                             // Whatever ended it wasn't the hand
            return;
        }
        if (_share < 1) {
            count(stage()->moment());
            show_share();
        }
        if (self && _timer) {
            const bool over = _share >= 1;
            stop();
            if (!over) {
                refuse("hold_longer");
            }
        }
    }
}

void HoldToConfirm::step()
{
    if (!stage()->usable(*this)) {              // Hidden with what it is in, by LVGL alone
        stop();
        return;
    }
    count({lv_tick_get(), false});
    show_share();
}

void HoldToConfirm::show_share()
{
    const float before = _share;
    _share = LV_MAX(before, LV_MIN(1.0f, static_cast<float>(_held) / static_cast<float>(LV_MAX(1, _options.ms))));
    invalidate();
    if (_share >= 1 && before < 1) {
        confirm();                              // Once. The ring stays full until it is let go of
    }
}

void HoldToConfirm::stop()
{
    if (_timer) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    _share = 0;
    invalidate();
}

void HoldToConfirm::activate(int stop)
{
    if (stop == 1 && asks()) {
        take_back();
        confirm();
    } else {
        refuse("hold_longer");
    }
}

void HoldToConfirm::enabled_changed()
{
    stop();
    Confirming::enabled_changed();
}

bool HoldToConfirm::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        if (!(asks() && question_box().contains(touch.x, touch.y)) && take_dial(0)) {
            pushed(true);
        }
    } else if (touch.phase != Touch::Drag || !stop_box(0).contains(touch.x, touch.y)) {
        pushed(false);
    }
    return false;                               // The page may be dragged from here, and that ends it
}

void HoldToConfirm::tapped(int x, int y)
{
    if (asks() && question_box().contains(x, y)) {      // Anywhere else down and up have said it all
        take_dial(1) ? activate(1) : void();
    }
}

Extent HoldToConfirm::measure(int width)
{
    const Theme &t = theme();
    const int high = t.control(Size::Medium);
    if (width == NATURAL) {
        width = LV_MIN(text_width(t.body(), label()) + high + (t.metrics.tiny ? 6 : t.px(28)), t.metrics.column());
    }
    return with_question({width, high + edge_height(t)});
}

void HoldToConfirm::paint(Painter &p)
{
    paint_question(p);
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const Look look = control_look(t, t.skin.one_bit() ? Variant::Outline : Variant::Soft, _tone, static_cast<uint8_t>(state() & ~PRESSED), behind());
    const Box face = p.box(stop_box(0), stop_radius(0), look);
    const uint32_t ground = look.filled ? look.fill : behind(), color = t.skin.one_bit() ? look.ink : readable(t.tone(enabled() ? _tone : Tone::Neutral).color, ground, 3);
    const int radius = face.h * 34 / 100, cx = face.x + face.h / 2 + (tiny ? 0 : t.px(4)), width = tiny ? 2 : LV_MAX(3, t.px(5));
    p.circle(cx, face.cy(), radius, tiny ? 1 : LV_MAX(1, t.px(2)), color);
    if (_share > 0) {
        p.arc(cx, face.cy(), radius, width, 0, 360 * _share, color, false);
    }
    if (!tiny) {
        p.icon(_options.icon ? *_options.icon : icons::check, cx, face.cy(), radius * 11 / 10, look.ink);
    }
    const int left = cx + radius + (tiny ? 2 : t.px(8));
    paint_words(p, {left, face.y, face.right() - left - (tiny ? 2 : t.px(16)), face.h}, look.ink);
}

Ref<HoldToConfirm> hold_to_confirm(lv_obj_t *parent, HoldToConfirmOptions options)
{
    return make_with<HoldToConfirm>(parent, std::move(options));
}

// --- SlideToConfirm -----------------------------------------------------------------------------------------------

SlideToConfirm::SlideToConfirm(lv_obj_t *parent, SlideToConfirmOptions options)
    : Confirming(parent, options.id, options.label, Confirm::Slide, options.tone, options.on_confirm), _options(std::move(options)), _at(*this, 0)
{
    set_width(_options.width);
}

int SlideToConfirm::way() const
{
    return LV_MAX(1, bounds().w - own_height());
}

void SlideToConfirm::put(float at)
{
    at = LV_CLAMP(0.0f, at, 1.0f);
    _step = static_cast<int>(floorf(at * STEPS + 0.001f));          // Only the end is the end
    _at.jump(at);
}

void SlideToConfirm::activate(int stop)
{
    if (stop == 1 && asks()) {
        take_back();
        confirm();
    }
}

void SlideToConfirm::taken()
{
    take_back();
    forgive();
    _done = _done && alone();
}

void SlideToConfirm::turned(int steps)
{
    _done = _done && steps > 0;
    if (_done) {
        return;
    }
    forgive();
    _step = LV_CLAMP(0, _step + LV_CLAMP(-STEPS, steps, STEPS), STEPS);
    _at.go(at(), theme().quick());
    if (_step == STEPS) {
        arrive();
    }
}

void SlideToConfirm::arrive()
{
    _done = true;
    _step = 0;
    _at.go(0, theme().normal());
    if (held() && !alone()) {
        stage()->let_go();
    }
    confirm();
}

void SlideToConfirm::give_up()
{
    _step = 0;
    _at.go(0, theme().normal());
    refuse("slide_further");
}

bool SlideToConfirm::next_part()
{
    if (!std::exchange(_done, false)) {
        give_up();
    }
    return false;
}

// Without a press, such as by back() or a tap beside it: nobody said that it should be done
void SlideToConfirm::let_go()
{
    if (!_dragged) {
        _step = 0;
        _at.go(0, theme().normal());
    }
}

bool SlideToConfirm::touch(const Touch &touch)
{
    if (touch.phase != Touch::Drag) {
        _done = false;
    }
    if (touch.phase == Touch::Drag && !_dragged && asks() && question_box().contains(touch.x - touch.dx, touch.y - touch.dy)) {
        return false;
    }
    if (touch.phase == Touch::Drag && (_dragged || _done || LV_ABS(touch.dx) >= LV_ABS(touch.dy))) {
        if (_done) {
            return true;
        }
        if (!_dragged) {
            forgive();
            take_back();
            if (!take_dial(0)) {
                return true;
            }
        }
        _dragged = true;
        put(static_cast<float>(touch.dx) / static_cast<float>(way()));
        if (_step == STEPS) {
            _dragged = false;
            arrive();
        }
        return true;
    }
    if (touch.phase == Touch::Up && _dragged) {
        _dragged = false;
        give_up();
    } else if (touch.phase == Touch::Cancel && _dragged) {
        _dragged = false;
        _step = 0;
        _at.go(0, theme().normal());
    }
    return false;
}

void SlideToConfirm::tapped(int x, int y)
{
    if (asks() && question_box().contains(x, y)) {
        take_dial(1) ? activate(1) : void();
    } else if (enabled() && take_dial(0)) {
        refuse("slide_further");
    }
}

Extent SlideToConfirm::measure(int width)
{
    return with_question({width == NATURAL ? theme().metrics.column() : width, theme().control(Size::Medium)});
}

void SlideToConfirm::paint(Painter &p)
{
    paint_question(p);
    const Box own = stop_box(0);
    const Theme &t = theme();
    const bool bit = t.skin.one_bit();
    Look track = control_look(t, bit ? Variant::Outline : Variant::Soft, _tone, static_cast<uint8_t>(state() & DISABLED), behind());
    track.deep = false;
    p.box(own, stop_radius(0), track);
    const int high = own.h, inset = t.metrics.tiny ? 2 : t.px(5), left = to_whole(LV_CLAMP(0.0f, _at.now(), 1.0f) * static_cast<float>(way()));
    // The words are in what is left of the way, and go as the handle comes
    if (left <= way() / 2 || refused()) {
        const int from = left + high, room = own.w - from - high / 3;
        paint_words(p, {from, 0, room, high}, track.ink);
    }
    Look handle = control_look(t, Variant::Solid, _tone, static_cast<uint8_t>(state() & DISABLED), track.filled ? track.fill : behind());
    handle.deep = false;
    const Box box = Box{left, 0, high, high}.inset(inset);
    p.box(box, t.control_radius(box.h), handle);
    p.icon(_options.icon ? *_options.icon : icons::chevron_right, box.cx(), box.cy(), t.metrics.tiny ? 11 : box.h / 2, handle.ink, 1.2f);
}

Ref<SlideToConfirm> slide_to_confirm(lv_obj_t *parent, SlideToConfirmOptions options)
{
    return make_with<SlideToConfirm>(parent, std::move(options));
}

// --- ReadFirst ----------------------------------------------------------------------------------------------------

ReadFirst::ReadFirst(lv_obj_t *parent, ReadFirstOptions options)
    : Confirming(parent, options.id.empty() ? make_id(options.title) : options.id, options.button, Confirm::Read, options.tone, options.on_confirm), _options(std::move(options))
{
    set_width(_options.width);
}

// One that is made anew in the place of another is another thing to read, too, also with the same id
void ReadFirst::restyled()
{
    if (!std::exchange(_there, true)) {
        stage()->renew(*this);
    }
}

void ReadFirst::set_text(std::string title, std::string text)
{
    if (title == _options.title && text == _options.text) {
        return;
    }
    _options.title = std::move(title);
    _options.text = std::move(text);
    _from = 0;
    _read = false;
    forgive();
    resize();
    stage()->renew(*this);                      // Who was shown the other text agreed to that one
}

void ReadFirst::describe(std::vector<Affordance> &to) const
{
    Confirming::describe(to);
    to.back().read_first = sentences({_options.title, _options.text});
}

void ReadFirst::scroll_to(int line)
{
    _from = LV_CLAMP(0, line, LV_MAX(0, static_cast<int>(_lines.size()) - _rows));
    if (!_read && _from + _rows >= static_cast<int>(_lines.size())) {
        _read = true;
        changed();
    }
    invalidate();
}

void ReadFirst::turned(int steps)
{
    forgive();
    scroll_to(_from + LV_CLAMP(-1000, steps, 1000));
}

void ReadFirst::activate(int stop)
{
    if (stop == 1) {
        if (_read) {
            confirm();
        } else {
            refuse("read_it_first");
        }
    }
}

bool ReadFirst::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _dragged_from = touch.y < _high ? _from : -1;
    } else if (touch.phase == Touch::Drag && _dragged_from >= 0 && LV_ABS(touch.dy) >= LV_ABS(touch.dx)) {
        const int to = _dragged_from - touch.dy / LV_MAX(1, theme().fonts.small.line), end = LV_MAX(0, static_cast<int>(_lines.size()) - _rows);
        if (to == _dragged_from || LV_CLAMP(0, to, end) == _from) {
            return _from != _dragged_from;      // At its end the page under it goes on
        }
        forgive();
        scroll_to(to);
        return true;
    }
    return false;
}

void ReadFirst::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    const int stop = stop_box(1).contains(x, y) ? 1 : 0;
    if (take_dial(stop, stop == 0) && stop) {
        activate(1);
    }
}

Box ReadFirst::stop_box(int stop) const
{
    const int gap = theme().metrics.gap;
    return stop == 0 ? Box{0, 0, bounds().w, _high} : Box{0, _high + gap, bounds().w, bounds().h - _high - gap};
}

int ReadFirst::stop_radius(int stop) const
{
    return stop == 0 ? theme().card_radius() : theme().control_radius(stop_box(1).h);
}

static int read_pad(const Theme &theme)
{
    return theme.metrics.tiny ? 3 : theme.px(20);
}

Extent ReadFirst::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        width = t.metrics.column();
    }
    const Face &face = t.fonts.small;
    const int pad = read_pad(t), head = _options.title.empty() ? 0 : t.body().cap + (t.metrics.tiny ? 3 : t.px(18));
    _lines = wrap_text(face, _options.text, width - 2 * pad - (t.metrics.tiny ? 4 : t.px(14)), 1000);
    const int most = (_options.height ? _options.height : t.metrics.height / 3) - 2 * pad - head;
    _rows = LV_CLAMP(1, (most - face.cap) / LV_MAX(1, static_cast<int>(face.line)) + 1, LV_MAX(1, static_cast<int>(_lines.size())));
    _from = LV_CLAMP(0, _from, LV_MAX(0, static_cast<int>(_lines.size()) - _rows));
    _read = _read || _rows >= static_cast<int>(_lines.size());
    _high = 2 * pad + head + (_rows - 1) * face.line + face.cap;
    return {width, _high + t.metrics.gap + t.control(Size::Medium) + edge_height(t)};
}

void ReadFirst::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const int pad = read_pad(t);
    const Box card = {0, 0, bounds().w, _high};
    Look look = card_look(t, behind());
    look.deep = false;
    p.box(card, stop_radius(0), look);
    int top = pad;
    if (!_options.title.empty()) {
        p.text(t.body(), _options.title, {pad, top, card.w - 2 * pad, t.body().cap}, Align::Left, look.ink);
        top += t.body().cap + (tiny ? 3 : t.px(18));
    }
    const Face &face = t.fonts.small;
    const auto first = _lines.begin() + LV_MIN(_from, static_cast<int>(_lines.size()));
    p.lines(face, {first, first + LV_MIN(_rows, static_cast<int>(_lines.end() - first))}, {pad, top, card.w - 2 * pad, card.h}, Align::Left, readable(colors.muted, look.fill));
    if (const int all = static_cast<int>(_lines.size()); all > _rows) {      // How far it was read
        const int wide = tiny ? 1 : t.px(4), high = card.bottom() - pad - top, part = LV_MAX(tiny ? 3 : t.px(16), high * _rows / all);
        const int x = card.right() - (tiny ? 3 : t.px(12));
        const int line = t.skin.one_bit() ? 1 : wide;           // It has only one colour, so the part is wider
        p.rect({x + (wide - line) / 2, top, line, high}, line / 2, readable(colors.outline, look.fill, 1.5f));
        p.rect({x, top + (high - part) * _from / LV_MAX(1, all - _rows), wide, part}, wide / 2, readable(colors.primary.color, look.fill, 3));
    }
    const Box place = stop_box(1);
    const uint8_t now = static_cast<uint8_t>((_read && enabled() ? 0 : DISABLED) | (pressed_stop() == 1 ? state() & PRESSED : 0));
    const int before = p.opa;
    p.opa = enabled() && !_read && t.skin.states.disabled_opa ? t.skin.states.disabled_opa : before;
    const Look button = control_look(t, _read ? Variant::Solid : Variant::Outline, _tone, now, behind());
    const Box face_of = p.box(place, stop_radius(1), button);
    p.opa = before;
    paint_words(p, face_of.inset(tiny ? 2 : t.px(16), 0), refused() ? readable(colors.background.on, behind()) : _read ? button.ink : readable(colors.muted, behind()));
}

Ref<ReadFirst> read_first(lv_obj_t *parent, ReadFirstOptions options)
{
    return make_with<ReadFirst>(parent, std::move(options));
}

} // namespace arx
