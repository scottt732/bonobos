#include "../gradient_field.hpp"
#include "../controls.hpp"
#include "../sizes.hpp"
#include "colour_paint.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

GradientField::GradientField(lv_obj_t *parent, GradientFieldOptions options) : Field(parent, options.id, options.label, "gradient", options.width), _options(std::move(options))
{
    gradient::parse("#000000, #ffffff", _stops);
    _names = {1, 2};
    _next = 3;
    hold_value(_options.value);
}

Reason GradientField::why_not(const std::string &text) const
{
    std::vector<gradient::Stop> stops;
    if (!gradient::parse(text, stops)) {
        return because("not_a_gradient");
    }
    const bool clear = std::any_of(stops.begin(), stops.end(), [](const gradient::Stop &one) { return colour::alpha_of(one.rgba) < 255; });
    return clear && !_options.alpha ? because("no_alpha_here") : Reason{};
}

int GradientField::find(int name) const
{
    const auto at = std::find(_names.begin(), _names.end(), name);
    return at == _names.end() ? -1 : static_cast<int>(at - _names.begin());
}

void GradientField::replace(std::vector<gradient::Stop> stops, std::vector<int> names)
{
    const std::vector<int> before = std::exchange(_names, std::move(names));
    _stops = std::move(stops);
    invalidate();
    stage()->rearranged(*this, [&](int stop) { return stop < static_cast<int>(before.size()) ? find(before[static_cast<size_t>(stop)]) : count() < gradient::MOST ? count() : -1; });
    forgive();
}

void GradientField::put(std::vector<gradient::Stop> stops, std::vector<int> names)
{
    const std::string before = value();
    replace(std::move(stops), std::move(names));
    if (value() != before) {
        outdated();
        _told = true;
        call(_options.on_change, value());
    }
}

// Those at the same number stay the same ones, as nobody can say which is which
void GradientField::hold_value(const std::string &text)
{
    std::vector<gradient::Stop> stops;
    if (why_not(text) || !gradient::parse(text, stops) || waits(0, [this, text] { hold_value(text); })) {
        return;                         // Its places are one thing, and a finger may be changing them
    }
    std::vector<int> names = _names.size() != stops.size() && !_said.names.empty() ? _said.names : _names;     // What a person added or took away isn't so
    names.resize(LV_MIN(names.size(), stops.size()));
    while (names.size() < stops.size()) {
        names.push_back(_next++);
    }
    _said = {stops, stops == _said.stops ? _said.names : names};
    names = _said.names;
    replace(std::move(stops), std::move(names));
}

bool GradientField::set_value(const std::string &text)
{
    if (why_not(text)) {
        return false;
    }
    hold_value(text);
    return true;
}

bool GradientField::take(const std::string &text)
{
    const std::string before = value();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before) {
        call(_options.on_change, value());
    }
    return true;
}

void GradientField::move(int stop, float at)
{
    if (stop < 0 || stop >= count()) {
        return;                         // An app may have said others meanwhile
    }
    std::vector<gradient::Stop> stops = _stops;
    const auto i = static_cast<size_t>(stop);
    stops[i].at = LV_CLAMP(stop ? stops[i - 1].at : 0.0f, at, i + 1 < stops.size() ? stops[i + 1].at : 1.0f);
    put(std::move(stops), _names);
}

void GradientField::color(int stop, uint32_t rgba)
{
    if (stop < 0 || stop >= count()) {
        return;
    }
    std::vector<gradient::Stop> stops = _stops;
    stops[static_cast<size_t>(stop)].rgba = _options.alpha ? rgba : rgba | 255;
    put(std::move(stops), _names);
}

bool GradientField::add(const gradient::Stop &stop)
{
    if (count() >= gradient::MOST) {
        return false;
    }
    std::vector<gradient::Stop> stops = _stops;
    std::vector<int> names = _names;
    const auto at = std::upper_bound(stops.begin(), stops.end(), stop, [](const gradient::Stop &a, const gradient::Stop &b) { return a.at < b.at; }) - stops.begin();
    stops.insert(stops.begin() + at, stop);
    names.insert(names.begin() + at, _next++);
    put(std::move(stops), std::move(names));
    return true;
}

bool GradientField::take_away(int stop)
{
    if (stop < 0 || stop >= count() || count() <= gradient::LEAST) {
        return false;
    }
    std::vector<gradient::Stop> stops = _stops;
    std::vector<int> names = _names;
    stops.erase(stops.begin() + stop);
    names.erase(names.begin() + stop);
    put(std::move(stops), std::move(names));
    return true;
}

// By steps of a percent, from one to the next
void GradientField::change(int part, int steps, int)
{
    if (part < count()) {
        const float now = _stops[static_cast<size_t>(part)].at * 100, near = roundf(now), from = fabsf(now - near) < 0.01f ? near : steps > 0 ? floorf(now) : ceilf(now);
        move(part, (from + static_cast<float>(LV_CLAMP(-100, steps, 100))) / 100);
    }
}

void GradientField::turned(int steps)
{
    forgive();
    change(dialed(), steps, -1);
}

bool GradientField::next_part()
{
    if (dialed() < count()) {
        edit(dialed());
    }
    return false;
}

void GradientField::activate(int stop)
{
    if (stop == count()) {
        const int name = _next;
        const Ref<GradientField> self(this);
        if (add(gradient::between(_stops)) && self && find(name) >= 0) {
            stage()->turn_to(this, find(name));         // On the new one, as it isn't where it should be yet
        }
    }
}

void GradientField::edit(int stop)
{
    if (_sheet || !obj()) {
        return;
    }
    const Busy busy(*this);
    const Ref<GradientField> self(this);
    const int name = _names[static_cast<size_t>(stop)];
    const bool tiny = theme().metrics.tiny;
    _sheet = sheet(*stage(), {tiny ? std::string() : label(), id() + "-sheet"});
    if (!_sheet || !obj() || stop >= count()) {
        return;                         // What it covers has let go, and that took this away
    }
    ColorOptions options;
    options.id = id() + "-picker";
    options.saturation = 100;
    options.alpha = _options.alpha ? 100 : -1;
    options.layout = _options.layout;
    options.size = _options.layout == ColorLayout::Sliders || tiny ? 0 : theme().px(280);
    options.on_rgba = [self, name](uint32_t rgba) {
        if (self && self->can_be_used() && self->find(name) >= 0) {
            const Busy busy(*self);
            self->color(self->find(name), rgba);
        }
    };
    color_picker(_sheet->content(), std::move(options))->set_rgba(_stops[static_cast<size_t>(stop)].rgba);
    lv_obj_t *row = in_a_row(_sheet->content());
    const Ref<Sheet> over = _sheet;
    if (count() > gradient::LEAST) {
        ButtonOptions gone;
        gone.label = word("remove");
        gone.id = id() + "-take-away";
        gone.size = Size::Small;
        gone.variant = Variant::Soft;
        gone.tone = Tone::Danger;
        gone.on_press = [self, name, over] {
            if (over) {
                over->close();
            }
            if (self && self->can_be_used()) {
                const Busy busy(*self);
                self->take_away(self->find(name));
            }
        };
        button(row, std::move(gone));
    }
    ButtonOptions done;
    done.label = word("done");
    done.id = id() + "-done";
    done.size = Size::Small;
    done.on_press = [over] {
        if (over) {
            over->close();
        }
    };
    button(row, std::move(done));
    _sheet->opened_by(*this);
}

std::string GradientField::note() const
{
    const int at = focused_stop();
    if (at < 0 || at >= count()) {
        return {};
    }
    const gradient::Stop &one = _stops[static_cast<size_t>(at)];
    return number_text(one.at * 100, 1, "%");
}

int GradientField::handle() const
{
    return sizes::GRADIENT_HANDLE.of(theme());
}

Extent GradientField::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, sizes::FIELD_HEAD.of(t) + (t.metrics.tiny ? 10 : t.px(52))};
}

// The handles stay within it, and the plus has the room at its end
Box GradientField::bar() const
{
    const Theme &t = theme();
    const int head = sizes::FIELD_HEAD.of(t), high = sizes::GRADIENT.of(t), plus = 2 * handle() + (t.metrics.tiny ? 2 : t.px(16));
    return {0, head + (bounds().h - head - high) / 2, bounds().w - plus, high};
}

Box GradientField::stop_box(int stop) const
{
    const Box bar = this->bar();
    const int radius = handle(), way = bar.w - 2 * radius;
    const int x = stop < count() ? bar.x + radius + to_whole(_stops[static_cast<size_t>(stop)].at * static_cast<float>(way)) : bounds().w - radius - 1;
    return {x - radius, bar.cy() - radius, 2 * radius + 1, 2 * radius + 1};
}

void GradientField::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    paint_head(p, sizes::FIELD_HEAD.of(t));
    const Box bar = this->bar();
    const int radius = handle(), round = LV_MIN(t.control_radius(bar.h), t.px(13));
    if (bit) {                                  // It has no colours: only where they are
        p.frame(bar, 0, 0xFFFFFF, tiny ? 1 : t.stroke());
    } else {
        if (_options.alpha) {
            paint_over_chequers(p, bar, round, 0, 0, 0);
        }
        const auto color = [&](int x) { return gradient::at(_stops, LV_CLAMP(0.0f, static_cast<float>(x - radius) / static_cast<float>(LV_MAX(1, bar.w - 2 * radius)), 1.0f)); };
        for (int x = 0; x < bar.w; x++) {       // Shorter at the round ends
            const int in = LV_MAX(0, round - LV_MIN(x, bar.w - 1 - x)), less = round - static_cast<int>(sqrtf(static_cast<float>(LV_MAX(0, round * round - in * in))));
            const uint32_t rgba = color(x);
            p.rect({bar.x + x, bar.y + less, 1, bar.h - 2 * less}, 0, colour::rgb_of(rgba), _options.alpha ? colour::percent_of(colour::alpha_of(rgba)) : 100);
        }
    }
    for (int pass = 0; pass < 2; pass++) {      // The one that the dial is on last, over its neighbours
        for (int i = 0; i < count(); i++) {
            const Box box = stop_box(i);
            if ((i == focused_stop()) == (pass == 1)) {
                paint_handle(p, box.cx(), box.cy(), radius, colour::rgb_of(_stops[static_cast<size_t>(i)].rgba), i == focused_stop() && held(), room_beside(box.cx()));
            }
        }
    }
    if (stops() > count()) {
        const Box box = stop_box(count());
        const uint32_t ink = readable(bit ? 0xFFFFFF : t.colors().primary.color, behind(), 3);
        if (!tiny) {
            p.circle(box.cx(), box.cy(), radius, t.px(2), readable(t.colors().outline, behind(), bit ? 4.5f : 2));
        }
        p.icon(icons::plus, box.cx(), box.cy(), tiny ? 11 : radius * 12 / 10, ink, 1.2f);
    }
}

bool GradientField::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grip = -1;
        for (int i = 0; i < count(); i++) {
            _grip = stop_box(i).inset(-theme().px(6)).contains(touch.x, touch.y) ? i : _grip;
        }
    } else if (touch.phase == Touch::Drag && _grip >= 0 && _grip < count() && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        const Box bar = this->bar();
        if (!take_dial(_grip, true) || _grip < 0 || _grip >= count()) {
            return true;
        }
        finger_has();
        move(_grip, static_cast<float>(lroundf(100 * static_cast<float>(touch.x - bar.x - handle()) / static_cast<float>(LV_MAX(1, bar.w - 2 * handle())))) / 100);
        return true;
    }
    return false;
}

// One that is held already shows its colour
void GradientField::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    int on = -1;
    for (int i = 0; i < stops(); i++) {
        on = stop_box(i).inset(-theme().px(6)).contains(x, y) && (on < 0 || on != focused_stop()) ? i : on;
    }
    if (on < 0) {
        stage()->tapped_beside();
    } else if (on == count()) {
        if (take_dial(on)) {
            activate(on);
        }
    } else if (stage()->has_dial() ? held() && focused_stop() == on : take_dial(on, true) && on < count()) {
        edit(on);                       // Without a dial there is nothing that it could wait for
    } else if (stage()->has_dial()) {
        stage()->focus(this, on, true);
    }
}

void GradientField::describe(std::vector<Affordance> &to) const
{
    Field::describe(to);
    const std::string name = label().empty() ? word("gradient") : label();
    const auto part = [&](Kind kind, const std::string &ending, const std::string &words) {
        Affordance one = about(kind);
        one.id += ending;
        one.label = word("label_and_part", {{"label", name}, {"part", words}});
        one.changed = false;                    // The first says so
        one.now.clear();
        return one;
    };
    Affordance list = part(Kind::List, "-colors", word("part_colors"));
    for (int i = 0; i < count(); i++) {
        const gradient::Stop &stop = _stops[static_cast<size_t>(i)];
        const std::string color = _options.alpha ? colour::rgba_text(stop.rgba) : colour::rgb_text(colour::rgb_of(stop.rgba));
        Affordance place = part(Kind::Range, "-" + name_of(i), word("part_place", {{"color", color}}));
        place.value = roundf(stop.at * 1000) / 10;
        place.min = i ? roundf(_stops[static_cast<size_t>(i) - 1].at * 1000) / 10 : 0;
        place.max = i + 1 < count() ? roundf(_stops[static_cast<size_t>(i) + 1].at * 1000) / 10 : 100;
        place.unit = "%";
        to.push_back(std::move(place));
        to.push_back(part(Kind::Action, "-" + name_of(i) + "-is", color));
        list.items.push_back({name_of(i), gradient::text({stop}, _options.alpha), false});
    }
    if (stops() > count()) {
        to.push_back(part(Kind::Action, "-add", word("part_add")));
    }
    if (count() > gradient::LEAST) {
        Affordance gone = part(Kind::Action, "-remove", word("part_remove"));
        gone.choose_from = id() + "-colors";
        to.push_back(std::move(gone));
    }
    list.total = count();
    to.push_back(std::move(list));
}

Result GradientField::perform(const std::string &which, const Operation &operation)
{
    if (which == id()) {
        return Field::perform(which, operation);
    }
    const std::string rest = which.substr(id().size());
    if (rest == "-colors") {
        return Result::Unsupported;
    }
    if (rest == "-add") {                       // Where there is most room, or a colour with its place
        if (operation.op != Op::Invoke) {
            return Result::Unsupported;
        }
        std::vector<gradient::Stop> one;
        if (!operation.option.empty()) {        // Read together with another one, as one alone is no gradient
            const std::string both = operation.option + ", " + operation.option;
            if (operation.option.find(',') != std::string::npos || operation.option.find('%') == std::string::npos || !gradient::parse(both, one) || (!_options.alpha && colour::alpha_of(one[0].rgba) < 255)) {
                return Result::BadArguments;
            }
        }
        return add(one.empty() ? gradient::between(_stops) : one[0]) ? Result::Done : Result::NoEffect;
    }
    for (int i = 0; i < count(); i++) {
        if (rest == "-remove") {
            if (operation.op != Op::Invoke) {
                return Result::Unsupported;
            }
            if (name_of(i) == operation.option) {
                return take_away(i) ? Result::Done : Result::NoEffect;
            }
        } else if (rest == "-" + name_of(i)) {
            if (operation.op == Op::Nudge) {
                bool told = false;
                std::swap(_told, told);
                change(i, operation.delta, -1);
                return std::exchange(_told, told) ? Result::Done : Result::NoEffect;
            }
            if (operation.op != Op::Set) {
                return Result::Unsupported;
            }
            if (!operation.option.empty()) {
                return Result::BadArguments;
            }
            move(i, operation.value / 100);
            return Result::Done;
        } else if (rest == "-" + name_of(i) + "-is") {
            uint32_t rgba = 0;
            if (operation.op == Op::Invoke && operation.option.empty()) {
                edit(i);
                return Result::Done;
            }
            if (operation.op != Op::Set && operation.op != Op::Invoke) {
                return Result::Unsupported;
            }
            if (!colour::parse(operation.option, rgba) || (!_options.alpha && colour::alpha_of(rgba) < 255)) {
                return Result::BadArguments;
            }
            color(i, rgba);
            return Result::Done;
        }
    }
    return rest == "-remove" ? operation.option.empty() ? Result::BadArguments : Result::UnknownOption : Result::Unknown;
}

Ref<GradientField> gradient_field(lv_obj_t *parent, GradientFieldOptions options)
{
    return make_field<GradientField>(parent, std::move(options));
}

} // namespace arx
