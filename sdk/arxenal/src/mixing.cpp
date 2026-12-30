#include "../mixing.hpp"
#include "../sizes.hpp"
#include "../units.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

// 0 dB at four fifths, -10 at a bit more than half and -30 at a fifth of a way from -60 to 6. The kit's own: every maker has another one
ValueScale level_scale(float min, float max)
{
    static constexpr double POINTS[][2] = {{0, -60}, {0.2, -30}, {0.55, -10}, {0.8, 0}, {1, 6}};
    const double low = static_cast<double>(min), high = static_cast<double>(max);
    const auto share = [&](double value) {
        for (size_t i = 1; i < 5; i++) {
            if (value <= POINTS[i][1] || i == 4) {
                const double slope = (POINTS[i][0] - POINTS[i - 1][0]) / (POINTS[i][1] - POINTS[i - 1][1]);
                return POINTS[i - 1][0] + (value - POINTS[i - 1][1]) * slope;
            }
        }
        return 1.0;
    };
    std::vector<ScalePoint> all = {{0, low}};
    const double from = share(low), to = share(high);
    for (const auto &[at, value] : POINTS) {
        if (value > low && value < high) {
            all.push_back({(at - from) / (to - from), value});
        }
    }
    all.push_back({1, high});
    return all;
}

std::vector<Band> level_bands()
{
    return {{-12, Tone::Success}, {-3, Tone::Warning}, {1000, Tone::Danger}};
}

// --- StereoMeter --------------------------------------------------------------------------------------------------

StereoMeter::StereoMeter(lv_obj_t *parent, StereoMeterOptions options) : Component(parent, id_or(options.id, options.label, "meter"), options.label), _options(std::move(options))
{
    if (_options.scale.kind == ScaleKind::Unsaid) {
        _options.scale = level_scale(_options.min, _options.max);
    }
    _options.bands = _options.bands.empty() ? level_bands() : _options.bands;
    _way = Travel(_options.min, _options.max, _options.step, _options.scale);
    set_width(_options.upright ? NATURAL : _options.width);
    set_touchable(static_cast<bool>(_options.on_clear));
}

void StereoMeter::set(Maybe left, Maybe right, Maybe peak_left, Maybe peak_right)
{
    const int before = sides();
    _options.left = left, _options.right = right, _options.peak_left = peak_left, _options.peak_right = peak_right;
    before == sides() ? invalidate() : resize();
}

void StereoMeter::set_clip(bool left, bool right)
{
    _options.clip_left = left, _options.clip_right = right;
    invalidate();
}

void StereoMeter::set_correlation(Maybe correlation)
{
    const bool before = _options.correlation.has_value();
    _options.correlation = correlation;
    before == correlation.has_value() ? invalidate() : resize();
}

void StereoMeter::activate(int)
{
    call(_options.on_clear);
}

void StereoMeter::describe(std::vector<Affordance> &to) const
{
    if (_options.on_clear) {
        Affordance one = about(Kind::Action);
        one.id += "-clear";
        one.label = word("label_and_part", {{"label", label().empty() ? word("meter") : label()}, {"part", word("part_clear")}});
        to.push_back(std::move(one));
    }
}

Result StereoMeter::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

std::string StereoMeter::reads() const
{
    const auto text = [&](const Maybe &value) { return value ? number_text(*value, _options.step, _options.unit) : word("not_known"); };
    std::vector<std::string> all;
    for (int side = 0; side < sides(); side++) {
        const Maybe &now = side ? _options.right : _options.left, &peak = side ? _options.peak_right : _options.peak_left;
        const std::string is = sides() == 1 ? text(now) : word("name_and_value", {{"name", word(side ? "side_right" : "side_left")}, {"value", text(now)}});
        all.push_back(joined({is, peak && now && *peak > *now ? word("peak", {{"peak", text(peak)}}) : std::string(), (side ? _options.clip_right : _options.clip_left) ? word("clipped") : std::string()}));
    }
    if (_options.correlation) {
        all.push_back(word("name_and_value", {{"name", word("correlation")}, {"value", number_text(LV_CLAMP(-1.0f, *_options.correlation, 1.0f), 0.1f)}}));
    }
    return word("label_and_value", {{"label", label().empty() ? word("meter") : label()}, {"value", joined(all)}});
}

Tone StereoMeter::tone_at(float value) const
{
    if (_options.hangs) {
        return _options.tone;
    }
    for (const Band &one : _options.bands) {
        if (value <= one.to) {
            return one.tone;
        }
    }
    return _options.bands.back().tone;
}

// How much is above, or left of, its bars
int StereoMeter::top() const
{
    const Theme &t = theme();
    return _options.upright ? (t.metrics.tiny ? 5 : t.px(18)) : title_height(t, !label().empty());
}

Extent StereoMeter::measure(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int thick = sizes::STEREO.of(t), gap = tiny ? 1 : t.px(5), bars = sides() * thick + (sides() - 1) * gap, more = _options.correlation ? (tiny ? 6 : t.px(28)) : 0;
    if (_options.upright) {
        const int ruler = _options.ruler && !tiny ? t.px(8) + text_width(t.fonts.small, "-60") : 0, name = tiny ? 0 : text_width(t.fonts.small, label());
        return {LV_MAX(LV_MAX(bars + ruler, name), _options.correlation ? t.px(60) : 0), top() + (_options.length > 0 ? _options.length : sizes::FADER.of(t)) + more + (label().empty() || tiny ? 0 : t.px(14) + t.fonts.small.cap)};
    }
    return {width == NATURAL ? t.metrics.column() : width, top() + (tiny ? 0 : t.px(4)) + bars + (_options.ruler && !tiny ? t.px(10) + t.fonts.small.cap : 0) + more + 1};
}

Box StereoMeter::bar(int side) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int thick = sizes::STEREO.of(t), gap = tiny ? 1 : t.px(5);
    if (_options.upright) {
        const int all = sides() * thick + (sides() - 1) * gap, ruler = _options.ruler && !tiny ? t.px(8) + text_width(t.fonts.small, "-60") : 0;
        return {LV_MAX(0, bounds().w - all - ruler) / 2 + side * (thick + gap), top(), thick, _options.length > 0 ? _options.length : sizes::FADER.of(t)};
    }
    const int lamp = tiny ? 5 : t.px(26);
    return {0, top() + (tiny ? 0 : t.px(4)) + side * (thick + gap), bounds().w - lamp, thick};
}

Box StereoMeter::lamp(int side) const
{
    const Theme &t = theme();
    const Box box = bar(side);
    const int size = t.metrics.tiny ? 3 : t.px(11);
    return _options.upright ? Box{box.x, box.y - size - (t.metrics.tiny ? 1 : t.px(5)), box.w, size} : Box{box.right() + (t.metrics.tiny ? 2 : t.px(8)), box.y, t.metrics.tiny ? 3 : t.px(18), box.h};
}

Box StereoMeter::stop_box(int) const
{
    const Box first = lamp(0), last = lamp(sides() - 1);
    const Box all = {first.x, first.y, last.right() - first.x, last.bottom() - first.y};
    return all.inset(theme().metrics.tiny ? 0 : -theme().px(5));
}

void StereoMeter::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit(), up = _options.upright;
    const Face &small = t.fonts.small;
    const uint32_t muted = readable(t.colors().muted, behind());
    const bool known = _options.left || _options.right;
    if (!label().empty()) {
        if (up && !tiny) {
            p.text(small, label(), {0, bounds().h - small.cap - 1, bounds().w, small.cap}, Align::Center, muted);
        } else if (!up) {
            const Maybe loudest = !_options.right || (_options.left && *_options.left > *_options.right) != _options.hangs ? _options.left : _options.right;
            paint_title(p, label(), known && loudest ? number_text(*loudest, _options.step, _options.unit) : "--", bounds().w, behind());
        }
    }
    const auto colored = [&](float value) { return bit ? 0xFFFFFF : readable(tone_color(t, tone_at(value)), behind(), 3); };
    for (int side = 0; side < sides(); side++) {
        const Box box = bar(side);
        const Maybe &now = side ? _options.right : _options.left, &peak = side ? _options.peak_right : _options.peak_left;
        const float is = now ? share(*now) : _options.hangs ? 1 : 0;
        p.track(box, _options.hangs ? is : 0, _options.hangs ? 1 : is, colored(now.value_or(_options.min)));
        if (peak && now && (_options.hangs ? *peak < *now : *peak > *now)) {
            const int thick = tiny ? 1 : LV_MAX(2, t.px(4)), all = (up ? box.h : box.w) - thick, at = to_whole(share(*peak) * static_cast<float>(all)), more = tiny ? 0 : t.px(2);
            p.rect(up ? Box{box.x - more, box.bottom() - at - thick, box.w + 2 * more, thick} : Box{box.x + at, box.y - more, thick, box.h + 2 * more}, 0, colored(*peak));
        }
        const bool clipped = side ? _options.clip_right : _options.clip_left;
        const Box lamp = this->lamp(side);
        if (clipped) {
            p.rect(lamp, tiny ? 0 : t.px(3), bit ? 0xFFFFFF : readable(t.colors().danger.color, behind(), 3));
        } else if (!_options.hangs) {
            p.frame(lamp, tiny ? 0 : t.px(3), bit ? 0xFFFFFF : dividing_line(t, behind()), tiny ? 1 : LV_MAX(1, t.px(2)));
        }
    }
    const Box first = bar(0), last = bar(sides() - 1);
    if (_options.ruler && !tiny) {
        const int room = up ? first.h / (2 * small.cap + t.px(8)) : first.w / t.px(52);
        int end = up ? bounds().h : -t.px(10);
        for (const float value : ruled(_way, LV_MAX(2, room))) {
            const std::string says = number_text(value, _options.step);
            const int wide = text_width(small, says) + 1;
            if (up) {
                const int y = first.bottom() - to_whole(share(value) * static_cast<float>(first.h));
                if (y + small.cap / 2 < end) {
                    p.text(small, says, {last.right() + t.px(8), y - small.cap / 2, wide, small.cap}, Align::Left, muted);
                    end = y - small.cap / 2 - t.px(6);
                }
            } else {
                const int x = first.x + to_whole(share(value) * static_cast<float>(first.w)), left = LV_CLAMP(0, x - wide / 2, bounds().w - wide);
                if (left > end + t.px(6)) {
                    p.text(small, says, {left, last.bottom() + t.px(10), wide, small.cap}, Align::Left, muted);
                    end = left + wide;
                }
            }
        }
    }
    if (_options.correlation) {                         // Its middle is 0: to the right both sides are alike
        const int y = up ? last.bottom() + (tiny ? 4 : t.px(18)) : last.bottom() + (_options.ruler && !tiny ? t.px(10) + small.cap : 0) + (tiny ? 4 : t.px(16)), thick = tiny ? 1 : t.px(4), half = tiny ? 1 : t.px(7);
        const Box way = up ? Box{half, y, bounds().w - 2 * half, thick} : Box{half, y, first.w - 2 * half, thick};
        const float is = LV_CLAMP(-1.0f, *_options.correlation, 1.0f);
        p.rect(way, 0, bit ? 0xFFFFFF : dividing_line(t, behind()));
        p.rect({way.cx(), way.y - half, tiny ? 1 : LV_MAX(1, t.px(2)), thick + 2 * half}, 0, muted);
        p.disc(way.x + to_whole((is + 1) / 2 * static_cast<float>(way.w)), way.cy(), half, bit ? 0xFFFFFF : readable(is < 0 ? t.colors().danger.color : t.colors().success.color, behind(), 3));
    }
}

Ref<StereoMeter> stereo_meter(lv_obj_t *parent, StereoMeterOptions options)
{
    return make_with<StereoMeter>(parent, std::move(options));
}

// --- MixerStrip ---------------------------------------------------------------------------------------------------

// A small switch with a letter on it, as a mixer has them
class LetterSwitch final : public Toggling {
public:
    LetterSwitch(lv_obj_t *parent, std::string id, std::string label, std::string letter, Tone tone, bool on, std::function<void(bool)> on_change)
        : Toggling(parent, std::move(id), std::move(label), on, std::move(on_change)), _letter(std::move(letter)), _tone(tone)
    {
    }

protected:
    Extent measure(int) override
    {
        const int size = sizes::STRIP_SWITCH.of(theme());
        return {size, size};
    }
    void paint(Painter &p) override
    {
        const Theme &t = theme();
        Look look = control_look(t, on() ? Variant::Solid : t.skin.one_bit() ? Variant::Outline : Variant::Soft, on() ? _tone : Tone::Neutral, static_cast<uint8_t>(state() & PRESSED), behind());
        look.deep = look.shines = false;
        p.box(bounds(), stop_radius(0), look);
        p.text(t.fonts.small, _letter, bounds(), Align::Center, look.ink);
    }
    int stop_radius(int) const override { return theme().metrics.tiny ? 1 : LV_MIN(theme().control_radius(bounds().h), theme().px(8)); }

public:
    void set_letter(std::string letter)
    {
        _letter = std::move(letter);
        invalidate();
    }

private:
    std::string _letter;
    Tone _tone;
};

// How far it is from the middle, as exactly as its step is: "20L", "C", "0.30R"
std::string MixerStrip::pan_text(float value) const
{
    const float by = value - _options.pan_middle, step = _options.pan_step;
    return units::rounded(fabsf(by), step) < step / 2 ? word("pan_middle") : word(by < 0 ? "pan_left" : "pan_right", {{"n", number_text(fabsf(by), step)}});
}

Says MixerStrip::own_or_kits(const Says &own, bool pan) const
{
    if (own.given()) {
        return own;
    }
    if (pan) {
        return [this](float value) { return pan_text(value); };
    }
    const float from = _options.min, all = LV_MAX(1e-6f, _options.max - _options.min);
    return _options.level_steps > 0 ? Says([from, all, steps = _options.level_steps](float value) { return number_text((value - from) / all * 100, steps > 100 ? 0.1f : 1, "%"); }) : Says();
}

MixerStrip::MixerStrip(lv_obj_t *parent, MixerStripOptions options) : Component(parent, id_or(options.id, options.label, "strip"), options.label), _options(std::move(options))
{
}

void MixerStrip::restyled()
{
    if (_level) {
        return;
    }
    show_overflow(obj());
    if (_options.on_pan) {
        DialOptions pan;
        pan.label = label_of("pan"), pan.id = id() + "-pan";
        const Travel way(_options.pan_min, _options.pan_max, _options.pan_step);
        _options.pan_step = way.step(), _options.pan_middle = within(way.min(), _options.pan_middle, way.max(), way.min());
        pan.value = std::isfinite(_options.pan) ? _options.pan : _options.pan_middle, pan.min = way.min(), pan.max = way.max(), pan.step = way.step();
        pan.size = sizes::STRIP_PAN.of(theme());
        pan.shows_label = false;
        pan.endless = true;
        pan.marks = {{_options.pan_middle}}, pan.default_value = _options.pan_middle, pan.fill_from = _options.pan_middle;
        pan.says = own_or_kits(_options.pan_says, true), pan.only_says = _options.pan_says.given();
        pan.on_change = [this](float value) { _options.pan = value, call(_options.on_pan, value); };
        _pan = dial(obj(), std::move(pan));
        _pan->without_time();
        _options.pan = _pan->value();
    }
    const auto add = [&](const char *part, const char *letter, Tone tone, bool &on, const std::function<void(bool)> &told) {
        return !told ? Ref<Toggling>() : Ref<Toggling>(make<LetterSwitch>(obj(), id() + "-" + part, label_of(part), letter_for(part, word(letter)), tone, on, [this, &on, &told](bool now) { on = now, call(told, now); }));
    };
    _mute = add("mute", "mute_letter", Tone::Warning, _options.mute, _options.on_mute);
    _solo = add("solo", "solo_letter", Tone::Primary, _options.solo, _options.on_solo);
    _arm = add("arm", "arm_letter", Tone::Danger, _options.arm, _options.on_arm);
    const int length = _options.length > 0 ? _options.length : theme().metrics.tiny ? 26 : theme().px(180);
    FaderOptions level;
    level.label = label_of("level"), level.id = id() + "-level";
    level.value = _options.level, level.takes_hold = _options.takes_hold, level.must_reach = _options.must_reach, level.unit = level_unit(), level.step = 0.1f;
    level.length = length;
    level.shows_label = level.shows_value = false;
    level.tone = _options.tone;
    const bool place = _options.level_steps > 0;
    if (place) {
        level.unit = "", level.min = _options.min, level.max = _options.max;
        level.scale = ScaleKind::Even, level.steps = _options.level_steps;
        level.fill = FillFrom::Start;
    } else {
        level.marks = {{0}}, level.default_value = 0;
        level.scale = level_scale(_options.min, _options.max);
    }
    level.says = own_or_kits(_options.level_says, false), level.only_says = _options.level_says.given();
    level.on_change = [this](float value) { _options.level = value, invalidate(), call(_options.on_level, value); };
    _level = fader(obj(), std::move(level));
    _options.level = _level->known() ? Maybe(_level->value()) : Maybe();
    if (_options.left || _options.right) {
        StereoMeterOptions meter;
        meter.id = id() + "-meter";
        meter.left = _options.left, meter.right = _options.right, meter.peak_left = _options.peak_left, meter.peak_right = _options.peak_right;
        meter.clip_left = _options.clip_left, meter.clip_right = _options.clip_right;
        meter.min = _options.min, meter.max = _options.max;
        meter.unit = level_unit();
        if (place) {                                    // Nobody knows from where on it is too loud
            meter.unit = "", meter.step = (_options.max - _options.min) / static_cast<float>(_options.level_steps);
            meter.scale = ScaleKind::Even, meter.bands = {{_options.max, _options.tone}};
        }
        meter.upright = true, meter.ruler = false;
        meter.length = length;
        _meter = stereo_meter(obj(), std::move(meter));
    }
    enabled_changed();
}

std::string MixerStrip::label_of(const char *part) const
{
    return word("label_and_part", {{"label", label().empty() ? word("strip") : label()}, {"part", heard_name(part, word(std::string("part_") + part))}});
}

void MixerStrip::parts_renamed()
{
    for (const auto &[one, part, letter] : {std::tuple<const Ref<Toggling> &, const char *, const char *>(_mute, "mute", "mute_letter"), {_solo, "solo", "solo_letter"}, {_arm, "arm", "arm_letter"}}) {
        if (one) {
            one->set_label(label_of(part));
            static_cast<LetterSwitch *>(one.get())->set_letter(letter_for(part, word(letter)));
        }
    }
    if (_pan) {
        _pan->set_label(label_of("pan"));
    }
    if (_level) {
        _level->set_label(label_of("level"));
    }
}

std::optional<Component::PartMark> MixerStrip::part_mark(const std::string &part) const
{
    const std::pair<const Component *, const char *> parts[] = {{_level.get(), "level"}, {_pan.get(), "pan"}, {_mute.get(), "mute"}, {_solo.get(), "solo"}, {_arm.get(), "arm"}};
    for (const auto &[one, name] : parts) {
        if (one && one->obj() && part == name) {
            lv_area_t own, its;
            lv_obj_get_coords(obj(), &own), lv_obj_get_coords(one->obj(), &its);
            PartMark mark = one->mark_of(0);
            mark.box.x += its.x1 - own.x1, mark.box.y += its.y1 - own.y1;
            return mark;
        }
    }
    return {};
}

void MixerStrip::enabled_changed()
{
    const std::pair<Component *, const char *> parts[] = {{_level.get(), "level"}, {_pan.get(), "pan"}, {_mute.get(), "mute"}, {_solo.get(), "solo"}, {_arm.get(), "arm"}};
    for (const auto &[one, name] : parts) {
        if (one) {
            const DisabledPart *off = this->off(name);
            one->set_enabled(enabled() && !off, off && !off->why.empty() ? off->why : why_disabled());
        }
    }
}

void MixerStrip::set_level_says(Says says)
{
    _options.level_says = std::move(says);
    if (_level) {
        _level->set_says(own_or_kits(_options.level_says, false), _options.level_says.given());
        invalidate();
    }
}

void MixerStrip::set_pan_says(Says says)
{
    _options.pan_says = std::move(says);
    if (_pan) {
        _pan->set_says(own_or_kits(_options.pan_says, true), _options.pan_says.given());
    }
}

void MixerStrip::set_level(float level)
{
    if (_level) {
        _level->set_value(level);
        _options.level = _level->known() ? Maybe(_level->value()) : Maybe();
        invalidate();
    }
}

void MixerStrip::set_unknown()
{
    if (_level) {
        _level->set_unknown();
        _options.level = {};
        invalidate();
    }
}

void MixerStrip::set_takes_hold(TakesHold how)
{
    _options.takes_hold = how;
    if (_level) {
        _level->set_takes_hold(how);
    }
}

void MixerStrip::set_must_reach(bool must)
{
    _options.must_reach = must;
    if (_level) {
        _level->set_must_reach(must);
    }
}

void MixerStrip::set_pan(float pan)
{
    if (_pan) {
        _pan->set_value(pan);
        _options.pan = _pan->value();
    }
}

static void say(const Ref<Toggling> &one, bool &is, bool on)
{
    if (one) {
        is = on;
        one->set_on(on);
        one->set_label(one->label());                   // Which draws it again
    }
}

void MixerStrip::set_mute(bool on)
{
    say(_mute, _options.mute, on);
}

void MixerStrip::set_solo(bool on)
{
    say(_solo, _options.solo, on);
}

void MixerStrip::set_arm(bool on)
{
    say(_arm, _options.arm, on);
}

void MixerStrip::set_meter(Maybe left, Maybe right, Maybe peak_left, Maybe peak_right)
{
    if (_meter) {
        _meter->set(left, right, peak_left, peak_right);
    }
}

void MixerStrip::set_clip(bool left, bool right)
{
    if (_meter) {
        _meter->set_clip(left, right);
    }
}

std::string MixerStrip::reads() const
{
    const std::string name = label().empty() ? word("strip") : label();
    const auto heard = [](const std::string &says) { return says.empty() ? word("not_known") : says; };
    std::vector<std::string> all = {!known() ? word("not_known") : _level ? heard(_level->text()) : number_text(level(), 0.1f, level_unit())};
    if (_pan) {
        all.push_back(word("name_and_value", {{"name", heard_name("pan", word("part_pan"))}, {"value", heard(_pan->text())}}));
    }
    for (const auto &[one, on, what] : {std::tuple<const Ref<Toggling> &, bool, const char *>(_mute, _options.mute, "mute"), {_solo, _options.solo, "solo"}, {_arm, _options.arm, "arm"}}) {
        if (one && on) {
            all.push_back(heard_name(what, word(std::string("part_") + what)));
        }
    }
    return word("label_and_value", {{"label", name}, {"value", joined(all)}});
}

Extent MixerStrip::measure(int)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int wide = sizes::STRIP.of(t), gap = tiny ? 1 : t.px(8);
    int y = label().empty() ? 0 : t.fonts.small.cap + (tiny ? 1 : t.px(12)), count = 0;
    if (_pan && _pan->obj()) {
        lv_obj_set_pos(_pan->obj(), (wide - _pan->size().w) / 2, y);
        y += _pan->size().h + gap;
    }
    for (const Ref<Toggling> &one : {_mute, _solo, _arm}) {
        count += one ? 1 : 0;
    }
    const int size = sizes::STRIP_SWITCH.of(t), apart = tiny ? 0 : LV_MAX(0, LV_MIN(t.px(3), (wide - 3 * size) / 2));
    int x = (wide - count * size - (count - 1) * apart) / 2;
    for (const Ref<Toggling> &one : {_mute, _solo, _arm}) {
        if (one && one->obj()) {
            lv_obj_set_pos(one->obj(), x, y);
            x += size + apart;
        }
    }
    y += count ? size + gap : 0;
    if (_level && _level->obj()) {
        const Extent own = _level->size(), meter = _meter && _meter->obj() ? _meter->size() : Extent{0, 0};
        const int beside = meter.w ? (tiny ? 1 : t.px(4)) : 0, left = LV_MAX(0, (wide - (tiny ? 11 : own.w) - beside - meter.w) / 2);
        lv_obj_set_pos(_level->obj(), left, y);
        if (meter.w) {                                  // Its bars are as high as the way of the fader
            lv_obj_set_pos(_meter->obj(), left + (tiny ? 11 : own.w) + beside, y + sizes::CAP_HEIGHT.of(t) / 2 - (tiny ? 5 : t.px(18)));
        }
        y += own.h;
    }
    return {wide, y + (tiny ? 0 : t.px(10) + t.fonts.small.cap)};
}

void MixerStrip::paint(Painter &p)
{
    const Theme &t = theme();
    const Face &small = t.fonts.small;
    p.text(small, label(), {0, 0, bounds().w, small.cap + 1}, Align::Center, readable(t.colors().background.on, behind()));
    if (!t.metrics.tiny) {
        p.text(small, _level ? _level->text() : std::string(), {0, bounds().h - small.cap - 1, bounds().w, small.cap}, Align::Center, readable(t.colors().muted, behind()));
    }
}

Ref<MixerStrip> mixer_strip(lv_obj_t *parent, MixerStripOptions options)
{
    return make_with<MixerStrip>(parent, std::move(options));
}

} // namespace arx
