#include "../controls.hpp"
#include "../sizes.hpp"

#include <algorithm>            // std::any_of: GCC for a chip has it from nowhere else
#include <cmath>

namespace arx {

// --- Toggling -----------------------------------------------------------------------------------------------------

Toggling::Toggling(lv_obj_t *parent, std::string id, std::string label, bool on, std::function<void(bool)> on_change)
    : Component(parent, std::move(id), std::move(label)), _on_change(std::move(on_change)), _on(on), _sway(*this, on ? 1 : 0)
{
    set_touchable(true);
}

void Toggling::set_on(bool on)
{
    if (on != _on || !_known) {
        const uint32_t ms = _known ? theme().quick() : 0;
        _on = on, _known = true;                // First, as where nothing moves the next line is the end of it already
        _sway.go(on ? 1 : 0, ms);
        invalidate();
        changed();
    }
}

void Toggling::forget()
{
    if (_known) {
        _on = _known = false;
        _sway.jump(0);
        invalidate();
        changed();
    }
}

void Toggling::land(bool on)
{
    if (on != _on || !_known) {
        set_on(on);
        call(_on_change, on);
    }
}

void Toggling::flip()
{
    if (_known) {
        land(!_on);
    }
}

void Toggling::reset()
{
    if (_reset_to) {
        land(*_reset_to);
    }
}

void Toggling::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Toggle);
    one.on = _on;
    one.unknown = !_known;
    one.standard_on = _reset_to;
    one.passing = _passing;
    to.push_back(std::move(one));
}

Result press_only(const Operation &operation)
{
    return operation.op != Op::Invoke ? Result::Unsupported : operation.option.empty() ? Result::Done : Result::BadArguments;     // It has none to choose
}

// "false" isn't false, and neither is 0.5: who sends that means something else. A flip has to say what it should be, or two of them
// on their way at once would undo each other
Result switch_only(const Operation &operation, bool &on)
{
    if (operation.op != Op::Flip && operation.op != Op::Set) {
        return Result::Unsupported;
    }
    const bool fine = operation.op == Op::Flip ? operation.on.has_value() : operation.value == 0 || operation.value == 1;
    if (!fine || !operation.option.empty()) {
        return Result::BadArguments;
    }
    on = operation.op == Op::Flip ? *operation.on : operation.value == 1;
    return Result::Done;
}

int moved_by(int now, const Operation &operation, int count)
{
    if (operation.op == Op::Focus) {
        const int to = operation.index;
        return to >= 0 && to < count ? to : -1;
    }
    return static_cast<int>(LV_CLAMP(static_cast<int64_t>(0), static_cast<int64_t>(now) + static_cast<int>(operation.delta), static_cast<int64_t>(count) - 1));
}

Result Toggling::perform(const std::string &, const Operation &operation)
{
    bool on = false;
    const Result can = switch_only(operation, on);
    if (can == Result::Done) {
        land(on);
    }
    return can;
}

// --- Choosing -----------------------------------------------------------------------------------------------------

Choosing::Choosing(lv_obj_t *parent, std::string id, std::string label, std::vector<Choice> choices, int chosen, std::function<void(int)> on_change)
    : Component(parent, std::move(id), std::move(label)), _choices(std::move(choices)), _on_change(std::move(on_change)),
      _chosen(chosen < static_cast<int>(_choices.size()) ? chosen : -1), _waits(_choices.empty() ? chosen : -1)
{
    give_ids(_choices);
    set_touchable(true);
}

void Choosing::set_choices(std::vector<Choice> choices)
{
    give_ids(choices);
    const std::vector<Choice> before = std::exchange(_choices, std::move(choices));
    const int waits = _choices.empty() ? _waits : std::exchange(_waits, -1);
    _chosen = before.empty() && waits >= 0 ? (waits < static_cast<int>(_choices.size()) ? waits : -1) : same_in(_choices, before, _chosen);
    resize();
    moved();
    stage()->rearranged(*this, [&](int stop) { return same_in(_choices, before, stop); });
}

void Choosing::choose(int index)
{
    const int count = static_cast<int>(_choices.size()), to = index >= 0 && index < count ? index : -1;
    _waits = count ? -1 : index;
    if (to != _chosen) {
        _chosen = to;
        moved();
        changed();
    }
}

int Choosing::now() const
{
    const int at = focused_stop() >= 0 ? focused_stop() : _chosen;
    return at < static_cast<int>(_choices.size()) ? at : -1;
}

void Choosing::activate(int stop)
{
    if (stop >= 0 && stop < static_cast<int>(_choices.size())) {
        choose(stop);
        call(_on_change, stop);
    }
}

void Choosing::reset()
{
    for (int i = 0; i < static_cast<int>(_choices.size()); i++) {
        if (_choices[static_cast<size_t>(i)].id == _reset_to && i != _chosen) {
            choose(i);
            call(_on_change, i);
            return;
        }
    }
}

void Choosing::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    for (size_t i = 0; i < _choices.size(); i++) {
        one.items.push_back({_choices[i].id, _choices[i].label, sets_one() && static_cast<int>(i) == _chosen});         // In one that only leads somewhere nothing is chosen, whoever went there
    }
    one.total = static_cast<int>(_choices.size());
    one.focused = now();
    one.sets = sets_one();
    one.standard_item = std::any_of(_choices.begin(), _choices.end(), [&](const Choice &choice) { return choice.id == _reset_to; }) ? _reset_to : std::string();
    to.push_back(std::move(one));
}

Result Choosing::perform(const std::string &, const Operation &operation)
{
    const int count = static_cast<int>(_choices.size()), now = this->now();
    switch (operation.op) {
    case Op::Move:
    case Op::Focus: {
        const int to = count ? moved_by(now, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        if (to >= stops()) {
            return Result::NoEffect;            // It is in the list and not for the dial, as the last part of a path
        }
        if (stage()->on_top(*this)) {
            stage()->turn_to(this, to);
        }
        changed();
        return Result::Done;
    }
    case Op::Select: {
        if (count == 0) {
            return Result::NoEffect;            // Nothing to choose from: rule 40
        }
        int at = operation.option.empty() ? now : -1;
        for (int i = 0; i < count && at < 0; i++) {
            at = _choices[static_cast<size_t>(i)].id == operation.option ? i : -1;
        }
        if (at < 0) {
            return Result::UnknownOption;
        }
        activate(at);
        return Result::Done;
    }
    default:
        return Result::Unsupported;
    }
}

// --- Button -------------------------------------------------------------------------------------------------------

Button::Button(lv_obj_t *parent, ButtonOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    set_width(_options.width);
    set_touchable(true);
    set_loading(_options.loading);
}

Button::~Button()
{
    if (_timer) {
        lv_timer_delete(_timer);
    }
}

void Button::set_icon(const Icon *icon)
{
    if (icon != _options.icon) {
        _options.icon = icon;
        resize();
    }
}

void Button::set_loading(bool loading)
{
    if (loading == this->loading()) {
        return;
    }
    if (loading) {
        _timer = lv_timer_create([](lv_timer_t *timer) {
            auto *self = static_cast<Button *>(lv_timer_get_user_data(timer));
            self->_turn += self->theme().normal() ? 0.045f : 0.125f;
            self->_turn -= floorf(self->_turn);
            self->invalidate();
        }, theme().normal() ? 40 : 250, this);
    } else {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    invalidate();
    changed();
}

void Button::activate(int)
{
    if (!loading()) {
        call(_options.on_press);
    }
}

static int icon_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 3 : theme.px(10);
}

Extent Button::measure(int width)
{
    const int height = theme().control(_options.size) + edge_height(theme());
    if (width == NATURAL) {
        if (_options.label.empty()) {
            return {height - edge_height(theme()), height};
        }
        const Face &face = _options.size == Size::Small ? theme().fonts.small : theme().fonts.text;
        width = text_width(face, label()) + (_options.icon ? theme().icon(_options.size) + icon_gap(theme()) : 0) + (theme().metrics.tiny ? 8 : height * 8 / 10);
        width = LV_CLAMP(height * 3 / 2, width, theme().metrics.column());
    }
    return {width, height};
}

void Button::paint(Painter &p)
{
    const uint8_t now = static_cast<uint8_t>(state() | (loading() ? LOADING : 0));
    const Look look = control_look(theme(), _options.variant, _options.tone, now, behind());
    const Box face = p.box(bounds(), stop_radius(0), look);
    const int size = theme().icon(_options.size);
    if (loading()) {
        p.spinner(face.cx(), face.cy(), size / 2, look.ink, _turn);
        return;
    }
    if (_options.label.empty()) {
        if (_options.icon) {
            p.icon(*_options.icon, face.cx(), face.cy(), size, look.ink);
        }
        return;
    }
    const Face &font = _options.size == Size::Small ? theme().fonts.small : theme().fonts.text;
    const int icon = _options.icon ? size + icon_gap(theme()) : 0;
    const int room = face.w - (theme().metrics.tiny ? 4 : face.h * 5 / 10) - icon;
    const int words = LV_MIN(room, text_width(font, label()));
    const int left = face.x + (face.w - words - icon) / 2;
    if (_options.icon) {
        p.icon(*_options.icon, left + size / 2, face.cy(), size, look.ink);
    }
    p.text(font, label(), {left + icon, face.y, words, face.h}, Align::Left, look.ink);
}

void Button::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.enabled = enabled() && !loading();
    one.primary = _options.primary;
    to.push_back(std::move(one));
}

Result Button::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done && loading()) {
        return Result::NoEffect;
    }
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

Ref<Button> button(lv_obj_t *parent, ButtonOptions options)
{
    return make_with<Button>(parent, std::move(options));
}

Ref<Button> icon_button(lv_obj_t *parent, const Icon &icon, std::string label, std::function<void()> on_press, Variant variant, Size size)
{
    ButtonOptions options;
    options.id = make_id(label);
    options.icon = &icon;
    options.variant = variant;
    options.tone = variant == Variant::Solid ? Tone::Primary : Tone::Neutral;
    options.size = size;
    options.on_press = std::move(on_press);
    Ref<Button> made = make<Button>(parent, std::move(options));
    made->name(std::move(label));
    return made;
}

// --- Segmented ----------------------------------------------------------------------------------------------------

Segmented::Segmented(lv_obj_t *parent, SegmentedOptions options)
    : Choosing(parent, std::move(options.id), std::move(options.label), std::move(options.choices), options.chosen, std::move(options.on_change)),
      _size(options.size), _at(*this, static_cast<float>(LV_MAX(0, options.chosen)))
{
    said(std::move(options.reset_to));
    set_width(options.width);
}

static int segment_pad(const Theme &theme)
{
    return theme.metrics.tiny ? 0 : theme.px(theme.skin.surface == Surface::Hairline || theme.skin.one_bit() ? 0 : 5);
}

Extent Segmented::measure(int width)
{
    const int height = theme().control(_size);
    if (width == NATURAL) {
        int widest = height;
        for (const Choice &choice : choices()) {
            const int words = choice.label.empty() ? 0 : text_width(theme().fonts.small, choice.label);
            const int icon = choice.icon ? theme().icon(Size::Small) + (words ? icon_gap(theme()) : 0) : 0;
            widest = LV_MAX(widest, words + icon + (theme().metrics.tiny ? 6 : height * 6 / 10));
        }
        width = LV_MIN(widest * static_cast<int>(choices().size()) + 2 * segment_pad(theme()), theme().metrics.column());
    }
    return {width, height};
}

static Box segment_box(const Theme &theme, Box all, int count, int stop)
{
    const Box in = all.inset(segment_pad(theme));
    count = LV_MAX(1, count);
    const int left = in.w * stop / count, right = in.w * (stop + 1) / count;
    return {in.x + left, in.y, right - left, in.h};
}

// What the words of one have, in a part that is so wide
static int segment_room(const Theme &theme, int wide, const Choice &choice)
{
    return wide - (theme.metrics.tiny ? 2 : theme.px(12)) - (choice.icon ? theme.icon(Size::Small) + (choice.label.empty() ? 0 : icon_gap(theme)) : 0);
}

bool Segmented::fits(const SegmentedOptions &options, const Theme &theme, int width)
{
    const Box all = {0, 0, width > 0 ? width : theme.metrics.column(), theme.control(options.size)};
    const int count = static_cast<int>(options.choices.size());
    for (int i = 0; i < count; i++) {
        const Choice &one = options.choices[static_cast<size_t>(i)];
        if (text_width(theme.fonts.small, one.label) > LV_MAX(0, segment_room(theme, segment_box(theme, all, count, i).w, one))) {
            return false;
        }
    }
    return true;
}

Box Segmented::stop_box(int stop) const
{
    return segment_box(theme(), bounds(), static_cast<int>(choices().size()), stop);
}

int Segmented::stop_radius(int) const
{
    return theme().control_radius(bounds().h - 2 * segment_pad(theme()));
}

void Segmented::moved()
{
    if (chosen() >= 0) {
        _at.go(static_cast<float>(chosen()), theme().quick() * 3 / 2);
    } else {
        invalidate();
    }
}

void Segmented::paint(Painter &p)
{
    const Skin &skin = theme().skin;
    const Colors &colors = theme().colors();
    const int stroke = theme().metrics.tiny ? 1 : theme().stroke();
    const bool lines = skin.surface == Surface::Hairline || skin.surface == Surface::Glow || skin.one_bit();
    if (skin.one_bit() || skin.surface == Surface::Hairline) {
        p.frame(bounds(), theme().control_radius(bounds().h), colors.outline, stroke);
    } else {
        p.rect(bounds(), theme().control_radius(bounds().h), colors.raised.color);
        if (lines) {
            p.frame(bounds(), theme().control_radius(bounds().h), colors.outline, stroke);
        }
    }
    if (chosen() >= 0) {
        const Box first = stop_box(0), last = stop_box(static_cast<int>(choices().size()) - 1);
        const float share = choices().size() > 1 ? _at.now() / static_cast<float>(choices().size() - 1) : 0;
        const Box at = {first.x + to_whole(static_cast<float>(last.x - first.x) * share), first.y, last.w, last.h};
        Look look = control_look(theme(), Variant::Solid, Tone::Primary, 0, colors.raised.color);
        look.deep = false;
        p.box(at, stop_radius(0), look);
    }
    for (int i = 0; i < stops(); i++) {
        const Choice &choice = choices()[static_cast<size_t>(i)];
        const Box box = stop_box(i);
        const float near = chosen() < 0 ? 1 : fabsf(_at.now() - static_cast<float>(i));
        const uint32_t behind_it = skin.surface == Surface::Hairline || skin.one_bit() ? behind() : colors.raised.color;
        const uint32_t color = near < 0.5f ? colors.primary.on : readable(pressed_stop() == i && (state() & PRESSED) ? colors.raised.on : colors.muted, behind_it);
        const int size = theme().icon(Size::Small);
        const int words = LV_MIN(text_width(theme().fonts.small, choice.label), segment_room(theme(), box.w, choice));
        const int icon = choice.icon ? size + (words > 0 ? icon_gap(theme()) : 0) : 0;
        const int left = box.x + (box.w - LV_MAX(0, words) - icon) / 2;
        if (choice.icon) {
            p.icon(*choice.icon, left + size / 2, box.cy(), size, color);
        }
        p.text(theme().fonts.small, choice.label, {left + icon, box.y, words, box.h}, Align::Left, color);
    }
}

Ref<Segmented> segmented(lv_obj_t *parent, SegmentedOptions options)
{
    return make_with<Segmented>(parent, std::move(options));
}

// --- Radio --------------------------------------------------------------------------------------------------------

Radio::Radio(lv_obj_t *parent, RadioOptions options)
    : Choosing(parent, std::move(options.id), std::move(options.label), std::move(options.choices), options.chosen, std::move(options.on_change))
{
    said(std::move(options.reset_to));
    set_width(options.width);
}

static int mark_size(const Theme &theme)
{
    return sizes::MARK.of(theme);
}

static int radio_pad(const Theme &theme) { return theme.metrics.tiny ? 2 : theme.px(14); }
static int radio_words(const Theme &theme) { return radio_pad(theme) + mark_size(theme) + theme.words_gap(); }       // Where they begin

bool Radio::fits(const RadioOptions &options, const Theme &theme, int width, int height)
{
    width = width > 0 ? width : theme.metrics.column();
    for (const Choice &one : options.choices) {
        if (text_width(theme.fonts.text, one.label) > LV_MAX(0, width - radio_words(theme) - radio_pad(theme))) {
            return false;
        }
    }
    return height <= 0 || theme.control(Size::Medium) * static_cast<int>(options.choices.size()) <= height;
}

Extent Radio::measure(int width)
{
    if (width == NATURAL) {
        for (const Choice &choice : choices()) {
            width = LV_MAX(width, text_width(theme().fonts.text, choice.label));
        }
        width += mark_size(theme()) + theme().words_gap() + 2 * theme().px(14);
    }
    return {width, theme().control(Size::Medium) * static_cast<int>(choices().size())};
}

Box Radio::stop_box(int stop) const
{
    const int high = bounds().h / LV_MAX(1, stops());
    const int gap = theme().metrics.tiny ? 0 : theme().px(4);
    return {0, stop * high + gap / 2, bounds().w, high - gap};
}

int Radio::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(stop_box(0).h), theme().px(20));
}

void Radio::paint(Painter &p)
{
    const Colors &colors = theme().colors();
    const int size = mark_size(theme()), stroke = theme().metrics.tiny ? 1 : LV_MAX(2, theme().stroke());
    const int pad = radio_pad(theme());
    const uint32_t under = behind();
    for (int i = 0; i < stops(); i++) {
        const Box box = stop_box(i);
        const bool on = i == chosen(), pressed = pressed_stop() == i && (state() & PRESSED);
        if (pressed) {
            p.rect(box, stop_radius(i), lightly_pressed(theme(), under));
        }
        const uint32_t line = on ? readable(colors.primary.color, under, 3) : readable(colors.outline, under, 3);
        const int cx = box.x + pad + size / 2, cy = box.cy();
        p.circle(cx, cy, size / 2, stroke, line);
        if (on) {
            p.disc(cx, cy, LV_MAX(2, size / 4), line);
        }
        const int left = radio_words(theme());
        p.text(theme().fonts.text, choices()[static_cast<size_t>(i)].label, {left, box.y, box.w - left - pad, box.h}, Align::Left, colors.background.on);
    }
}

Ref<Radio> radio(lv_obj_t *parent, RadioOptions options)
{
    return make_with<Radio>(parent, std::move(options));
}

// --- Switch -------------------------------------------------------------------------------------------------------

Extent switch_size(const Theme &theme)
{
    return {sizes::SWITCH_WIDTH.of(theme), sizes::SWITCH_HEIGHT.of(theme)};
}

void paint_switch(Painter &p, Box box, float on, bool pressed)
{
    const Theme &theme = p.theme;
    const Colors &colors = theme.colors();
    const bool lit = on > 0.5f;
    const int radius = theme.control_radius(box.h);
    const int stroke = theme.metrics.tiny ? 1 : theme.stroke();
    const float place = LV_CLAMP(0.0f, on, 1.0f);
    const Look look = switch_look(theme, lit);
    if (theme.skin.one_bit()) {
        const int half = box.w / 2;
        const Box block = {box.x + to_whole(place * (box.w - half)), box.y, half, box.h};
        if (lit) {
            p.rect(box, 0, 0xFFFFFF);
        } else {
            p.frame(box, 0, 0xFFFFFF, stroke);
        }
        p.rect(block.inset(2 * stroke), 0, lit ? 0 : 0xFFFFFF);
        return;
    }
    if (!look.filled) {
        p.frame(box, radius, look.line, stroke);
    } else {                // On its way from one colour to the other
        const Look off = switch_look(theme, false);
        p.rect(box, radius, mix(off.filled ? off.fill : colors.raised.color, colors.primary.color, static_cast<int>(place * 100)));
    }
    const int pad = LV_MAX(2, box.h / 9) + (pressed ? 1 : 0), high = box.h - 2 * pad;
    const int wide = theme.skin.control_round >= 30 ? high : high * 3 / 4;
    const int left = box.x + pad + to_whole(on * (box.w - 2 * pad - wide));
    const Box block = {left, box.y + pad, wide, high};
    p.rect(block, theme.skin.control_round >= 30 ? LV_RADIUS_CIRCLE : theme.control_radius(high), look.ink);
}

Switch::Switch(lv_obj_t *parent, SwitchOptions options)
    : Toggling(parent, std::move(options.id), std::move(options.label), options.on.value_or(false), std::move(options.on_change)), _shows_label(options.shows_label)
{
    if (!options.on) {
        forget();
    }
    said(options.reset_to, options.passing);
    set_width(options.width);
}

// As far in as the words of rows and sliders
static int switch_pad(const Theme &theme)
{
    return theme.metrics.tiny ? 0 : theme.px(18);
}

Extent Switch::measure(int width)
{
    const Extent size = switch_size(theme());
    if (label().empty() || !_shows_label) {
        return {size.w, size.h};
    }
    if (width == NATURAL) {
        width = LV_MIN(theme().metrics.column(), text_width(theme().fonts.text, label()) + theme().words_gap() + size.w + 2 * switch_pad(theme()));
    }
    return {width, theme().metrics.tiny ? theme().control(Size::Medium) : LV_MAX(size.h, theme().control(Size::Small))};
}

void Switch::paint(Painter &p)
{
    const Extent size = switch_size(theme());
    const bool words = _shows_label && !label().empty();
    const int pad = words ? switch_pad(theme()) : 0;
    const Box box = {bounds().w - size.w - pad, (bounds().h - size.h) / 2, size.w, size.h};
    if (known()) {
        paint_switch(p, box, sway(), state() & PRESSED);
    } else {                                    // What moves on it would say how it is
        const uint32_t under = behind();
        p.frame(box, theme().control_radius(box.h), theme().skin.one_bit() ? 0xFFFFFF : readable(theme().colors().outline, under, 3), theme().metrics.tiny ? 1 : LV_MAX(1, theme().stroke()));
        p.text(theme().fonts.small, "--", box, Align::Center, readable(theme().colors().muted, under));
    }
    if (words) {
        p.text(theme().fonts.text, label(), {pad, 0, box.x - theme().words_gap() - pad, bounds().h}, Align::Left, theme().colors().background.on);
    }
}

std::string Switch::reads() const
{
    return known() ? std::string() : label().empty() ? word("not_known") : word("label_and_value", {{"label", label()}, {"value", word("not_known")}});
}

Ref<Switch> toggle(lv_obj_t *parent, SwitchOptions options)
{
    return make_with<Switch>(parent, std::move(options));
}

// --- Checkbox -----------------------------------------------------------------------------------------------------

Checkbox::Checkbox(lv_obj_t *parent, CheckboxOptions options)
    : Toggling(parent, std::move(options.id), std::move(options.label), options.on, std::move(options.on_change))
{
    said(options.reset_to, options.passing);
    set_width(options.width);
}

Extent Checkbox::measure(int width)
{
    const int pad = theme().metrics.tiny ? 0 : theme().px(8);
    if (width == NATURAL) {
        width = mark_size(theme()) + 2 * pad + (label().empty() ? 0 : theme().words_gap() + text_width(theme().fonts.text, label()));
        width = LV_MIN(width, theme().metrics.column());
    }
    return {width, theme().control(theme().metrics.tiny ? Size::Medium : Size::Small)};
}

void Checkbox::paint(Painter &p)
{
    const Colors &colors = theme().colors();
    const int size = mark_size(theme()), pad = theme().metrics.tiny ? 0 : theme().px(8);
    const Box box = {pad, (bounds().h - size) / 2, size, size};
    const int radius = theme().skin.control_round ? LV_MAX(2, size * LV_MIN(60, static_cast<int>(theme().skin.control_round)) / 200) : 0;
    const uint32_t under = behind();
    if (on()) {
        p.rect(box, radius, colors.primary.color);
        p.icon(icons::check, box.cx(), box.cy(), size * 8 / 10, colors.primary.on, 1.4f);
    } else {
        p.frame(box, radius, readable(colors.outline, under, 3), theme().metrics.tiny ? 1 : LV_MAX(2, theme().stroke()));
        if (state() & PRESSED) {
            p.rect(box.inset(box.w / 4), 0, colors.outline);
        }
    }
    const int left = box.right() + theme().words_gap();
    p.text(theme().fonts.text, label(), {left, 0, bounds().w - left - pad, bounds().h}, Align::Left, colors.background.on);
}

Ref<Checkbox> checkbox(lv_obj_t *parent, CheckboxOptions options)
{
    return make_with<Checkbox>(parent, std::move(options));
}

// --- Chip ---------------------------------------------------------------------------------------------------------

Chip::Chip(lv_obj_t *parent, ChipOptions options)
    : Toggling(parent, std::move(options.id), std::move(options.label), options.on, std::move(options.on_change)), _icon(options.icon)
{
    said(options.reset_to, options.passing);
    set_width(options.width);
}

Extent Chip::measure(int width)
{
    const int height = theme().control(Size::Small) + edge_height(theme());
    if (width == NATURAL) {
        width = text_width(theme().fonts.small, label()) + (theme().metrics.tiny ? 6 : theme().control(Size::Small) * 8 / 10) + (_icon ? theme().icon(Size::Small) + icon_gap(theme()) : 0);
    }
    return {width, height};
}

void Chip::paint(Painter &p)
{
    const Look look = control_look(theme(), on() ? Variant::Solid : theme().skin.one_bit() ? Variant::Outline : Variant::Soft, on() ? Tone::Primary : Tone::Neutral, state(), behind());
    const Box face = p.box(bounds(), stop_radius(0), look);
    const int size = theme().icon(Size::Small), icon = _icon ? size + icon_gap(theme()) : 0;
    const int words = LV_MIN(face.w - icon - 2, text_width(theme().fonts.small, label()));
    const int left = face.x + (face.w - words - icon) / 2;
    if (_icon) {
        p.icon(*_icon, left + size / 2, face.cy(), size, look.ink);
    }
    p.text(theme().fonts.small, label(), {left + icon, face.y, words, face.h}, Align::Left, look.ink);
}

Ref<Chip> chip(lv_obj_t *parent, ChipOptions options)
{
    return make_with<Chip>(parent, std::move(options));
}

} // namespace arx
