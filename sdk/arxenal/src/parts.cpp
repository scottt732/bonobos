#include "../parts.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

void Parted::set_parts(std::vector<ControlPart> parts, std::vector<std::vector<int>> places)
{
    std::vector<std::string> before;
    for (const std::vector<int> &place : _places) {
        before.push_back(piece(place[0]).ending);
    }
    _parts = std::move(parts);
    _places = std::move(places);
    mark_parts();
    _endings.clear();
    for (const ControlPart &one : _parts) {
        _endings += (_endings.empty() ? "" : " ") + one.ending;
    }
    if (!std::exchange(_made, true)) {
        return;                                 // It is being made
    }
    resize();
    stage()->rearranged(*this, [&](int stop) {
        for (int i = 0; i < this->places() && stop >= 0 && stop < static_cast<int>(before.size()); i++) {
            if (piece(first_in(i)).ending == before[static_cast<size_t>(stop)]) {
                return i;
            }
        }
        return -1;
    });
}

void Parted::mark_parts()
{
    for (ControlPart &one : _parts) {
        const DisabledPart *off = this->off(name_of(one));
        one.off = off, one.why = off ? off->why : std::string();
    }
}

std::string Parted::name_of(const ControlPart &part) { return part.name.empty() ? part.ending.substr(LV_MIN(part.ending.size(), static_cast<size_t>(1))) : part.name; }

int Parted::named(const std::string &part) const
{
    for (int i = 0; i < count(); i++) {
        if (name_of(piece(i)) == part) {
            return i;
        }
    }
    return -1;
}

std::optional<Component::PartMark> Parted::part_mark(const std::string &part) const
{
    const int index = named(part), place = index < 0 ? -1 : place_of(index);
    return place < 0 ? std::nullopt : std::optional<PartMark>(mark_of(place));
}

void Parted::parts_changed()
{
    const int held = in_hand();
    mark_parts();
    if (held < 0 || usable(held)) {
        return;
    }
    const std::vector<int> &place = _places[static_cast<size_t>(stage()->focused_stop())];
    for (size_t i = 0; i < place.size(); i++) {
        if (has_finger(place[i]) && usable(place[i])) {
            _at = static_cast<int>(i), _leaving = 0;    // A finger is for two of them, and goes on with this one
            return;
        }
    }
    stage()->let_go();
}

int Parted::first_usable(int from) const
{
    const std::vector<int> &place = _places[static_cast<size_t>(stage()->focused_stop())];
    while (from < static_cast<int>(place.size()) && !usable(place[static_cast<size_t>(from)])) {
        from++;
    }
    return from;
}

bool Parted::can_use(int stop) const
{
    return stop >= places() || std::any_of(_places[static_cast<size_t>(stop)].begin(), _places[static_cast<size_t>(stop)].end(), [&](int part) { return !piece(part).off; });         // One without anything to be for is still a place
}

int Parted::find(const std::string &ending) const
{
    for (int i = 0; i < count(); i++) {
        if (piece(i).ending == ending) {
            return i;
        }
    }
    return -1;
}

int Parted::place_of(int part) const
{
    for (size_t i = 0; i < _places.size(); i++) {
        if (std::find(_places[i].begin(), _places[i].end(), part) != _places[i].end()) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool Parted::holds() const
{
    const int stop = stage() && stage()->focused() == this ? stage()->focused_stop() : -1;
    if (stop >= places()) {
        return false;
    }
    if (stop < 0) {
        return std::any_of(_places.begin(), _places.end(), [&](const std::vector<int> &one) { return piece(one[0]).kind == Kind::Range; });
    }
    const std::vector<int> &place = _places[static_cast<size_t>(stop)];
    return piece(place[0]).kind == Kind::Range && std::any_of(place.begin(), place.end(), [&](int part) { return usable(part); });
}

int Parted::in_hand() const
{
    if (!held() || !holds()) {
        return -1;
    }
    const std::vector<int> &place = _places[static_cast<size_t>(stage()->focused_stop())];
    return place[static_cast<size_t>(LV_CLAMP(0, _at, static_cast<int>(place.size()) - 1))];
}

bool Parted::next_part()
{
    _leaving = 0;
    _at = first_usable(_at + 1);
    return _at < static_cast<int>(_places[static_cast<size_t>(stage()->focused_stop())].size());
}

bool Parted::hold_place(int stop)
{
    if (stop >= 0 && stop < places()) {
        for (const int part : std::vector<int>(_places[static_cast<size_t>(stop)])) {
            if (usable(part)) {
                return hold_part(part);
            }
        }
    }
    return false;
}

bool Parted::hold_part(int part)
{
    const int place = place_of(part);
    if (place < 0 || !usable(part) || !take_dial(place, true) || place >= places()) {
        return false;
    }
    const std::vector<int> &all = _places[static_cast<size_t>(place)];
    _at = static_cast<int>(std::find(all.begin(), all.end(), part) - all.begin());
    _leaving = 0;
    invalidate();
    return true;
}

void Parted::activate(int stop)
{
    if (stop >= 0 && stop < places()) {
        press_part(first_in(stop));
    }
}

void Parted::press_part(int index)
{
    ControlPart &one = piece(index);
    if (!usable(index)) {
        return;
    }
    if (one.kind == Kind::Toggle) {
        one.on = !one.on;
        invalidate();
        changed();
        part_changed(index);
    } else if (one.kind == Kind::Action) {
        invalidate();
        part_pressed(index);
    }
}

bool Parted::put(int index, float value)
{
    ControlPart &one = piece(index);
    value = moved(index, std::isfinite(value) ? value : one.value);
    return land(index, value);
}

bool Parted::land(int index, float value)
{
    ControlPart &one = piece(index);
    const float least = one.way.scaled() ? 0 : one.way.step() * 1e-3f;
    if (fabsf(value - one.value) <= least) {
        return false;
    }
    one.value = value;
    invalidate();
    changed();
    outdated(index);
    part_changed(index);
    return true;
}

void Parted::set_part(int index, float value)
{
    ControlPart &one = piece(index);
    value = within(one.way.min(), value, one.way.max(), one.value);
    if (value != one.value) {
        one.value = value;
        _leaving = 0;
        invalidate();
        changed();
    }
}

void Parted::turned(int steps)
{
    const int index = in_hand();
    if (index >= 0) {
        int leaving = _leaving;
        const float to = piece(index).way.turned(piece(index).value, steps, 1, leaving);
        _leaving = leaving;
        put(index, to);
    }
}

static std::optional<std::string> own_words(const ControlPart &part)
{
    return part.says.own(part.value, [&](float one) { return within(part.way.min(), one, part.way.max(), NAN); });
}

std::string Parted::heard(int index) const
{
    const std::string says = written(index);
    return says.empty() ? word("not_known") : says;
}

std::string Parted::written(int index) const
{
    const ControlPart &one = piece(index);
    if (const std::optional<std::string> own = own_words(one)) {
        return *own;
    }
    const std::string says = part_says(index, one.value);
    return says.empty() ? number_text(one.value, one.way.exact(one.value), one.unit) : says;
}

void Parted::describe(std::vector<Affordance> &to) const
{
    for (int i = 0; i < count(); i++) {
        const ControlPart &is = piece(i);
        if (!is.offered) {
            continue;
        }
        Affordance one = about(is.kind);
        one.id += is.ending;
        one.label = is.label;
        one.enabled = one.enabled && usable(i);
        one.why_disabled = is.why.empty() ? one.why_disabled : is.why;
        one.on = is.on;
        one.primary = is.primary;
        if (is.kind == Kind::Range) {
            one.value = is.value, one.min = is.way.min(), one.max = is.way.max(), one.step = is.way.step(), one.unit = is.unit, one.marks = is.way.marks();
            one.says = own_words(is);
            if (const std::string says = part_says(i, is.value); !one.says && !says.empty()) {
                one.says = says;
            }
            if (is.way.scaled()) {
                one.scale = is.way.scale(), one.steps = is.way.steps(), one.at = is.way.at(is.value);
            }
            if (is.standard) {
                one.standard = is.sprung ? within(is.way.min(), *is.standard, is.way.max(), is.way.min()) : is.way.taken(*is.standard, is.way.min());
            }
            one.sprung = one.passing = is.sprung;
        }
        to.push_back(std::move(one));
    }
}

Result Parted::perform(const std::string &which, const Operation &operation)
{
    const int index = which.size() > id().size() ? find(which.substr(id().size())) : -1;
    if (index < 0) {
        return Result::Unknown;
    }
    const ControlPart &one = piece(index);
    if (one.kind == Kind::Action) {
        const Result can = press_only(operation);
        if (can == Result::Done) {
            press_part(index);
        }
        return can;
    }
    if (one.kind == Kind::Toggle) {
        bool on = false;
        const Result can = switch_only(operation, on);
        if (can == Result::Done && on != one.on) {
            press_part(index);
        }
        return can;
    }
    if (operation.op == Op::Nudge) {
        return put(index, one.way.moved(one.value, operation.delta)) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || operation.value.is_there() == operation.at.has_value() || (operation.at && !one.way.scaled())) {
        return Result::BadArguments;
    }
    land(index, kept(index, operation.at ? one.way.value(*operation.at) : one.way.taken(operation.value, one.value)));
    return Result::Done;
}

Component::PartMark line_mark(const Theme &theme, Box field, int x, int y, bool upright)
{
    const bool tiny = theme.metrics.tiny;
    const int room = focus_room(theme, true) + (tiny ? 0 : theme.px(2)), half = tiny ? 2 : theme.px(6);
    const Box in = field.inset(room);
    return {upright ? Box{x - half, in.y, 2 * half + 1, in.h} : Box{in.x, y - half, in.w, 2 * half + 1}, half};
}

int title_height(const Theme &theme, bool there)
{
    return there ? sizes::HEAD.of(theme) : 0;
}

void paint_sign(Painter &p, const Icon &sign, int cx, int cy, int size, uint32_t ink)
{
    if (!p.theme.metrics.tiny || (&sign != &icons::play && &sign != &icons::stop && &sign != &icons::record)) {
        p.icon(sign, cx, cy, size, ink);
    } else if (&sign == &icons::play) {
        for (int i = 0; i < 3; i++) {
            p.rect({cx - 1 + i, cy - 2 + i, 1, 5 - 2 * i}, 0, ink);
        }
    } else if (&sign == &icons::stop) {
        p.rect({cx - 2, cy - 2, 5, 5}, 0, ink);
    } else {                                            // Round, with a hole, so that it isn't taken for a square
        p.rect({cx - 1, cy - 2, 3, 5}, 0, ink), p.rect({cx - 2, cy - 1, 5, 3}, 0, ink);
        p.rect({cx, cy, 1, 1}, 0, ink ? 0 : 0xFFFFFF);
    }
}

void paint_title(Painter &p, const std::string &label, const std::string &value, int width, uint32_t behind, bool strong)
{
    const Theme &t = p.theme;
    const int pad = t.metrics.tiny ? 0 : t.px(4), high = sizes::HEAD.of(t), wide = LV_MIN(text_width(t.body(), value) + 1, width * 7 / 10);
    const uint32_t ink = readable(t.colors().background.on, behind);
    if (t.metrics.tiny && !value.empty() && text_width(t.body(), label) + text_width(t.body(), value) + 4 > width) {       // There is room for one of them, and what somebody is on matters more
        p.text(t.body(), value, {0, 0, width, high}, Align::Right, ink);
        return;
    }
    p.text(t.body(), value, {width - pad - wide, 0, wide, high}, Align::Right, strong ? readable(t.colors().primary.color, behind) : ink);
    p.text(t.body(), label, {pad, 0, width - wide - 2 * pad - (value.empty() ? 0 : t.metrics.gap), high}, Align::Left, ink);
}

} // namespace arx
