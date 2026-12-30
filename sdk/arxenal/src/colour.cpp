#include "../colour.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>
#include "../letters.hpp"
#include "colour_paint.hpp"

namespace arx {

// --- ColorField ---------------------------------------------------------------------------------------------------

ColorField::ColorField(lv_obj_t *parent, ColorFieldOptions options) : Field(parent, options.id, options.label, "color", options.width), _options(std::move(options))
{
    set_value(_options.value.value_or(""));
    begins(_options.value.has_value(), _options.value == "");
}

Reason why_not_color(const std::string &text, bool alpha)
{
    uint32_t rgba = 0;
    colour::Form form = colour::Form::Rgb;
    return !colour::parse(text, rgba, &form) ? because("not_a_color") : colour::has_alpha(form) && !alpha ? because("no_alpha_here") : Reason{};
}

bool ColorField::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    uint32_t rgba = 0;
    colour::Form form = colour::Form::Rgb;
    if (!colour::parse(text, rgba, &form) || (colour::has_alpha(form) && !_options.alpha)) {
        return false;
    }
    _rgba = rgba;
    has_one();
    invalidate();
    changed();
    return true;
}

bool ColorField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value(), rgba());
    }
    return true;
}

void ColorField::change(int part, int steps, int)
{
    const int shift = 28 - 4 * part, digit = static_cast<int>(_rgba >> shift & 15);
    const uint32_t to = (_rgba & ~(15u << shift)) | static_cast<uint32_t>(turned_by(digit, steps, 16)) << shift;
    if (to != _rgba || !has_value()) {
        _rgba = to;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value(), _rgba);
    }
}

Field::Typed ColorField::enter_part(int part, const std::string &run)
{
    std::string text = as_text();
    if (!octets::is_digit(run.back())) {
        return Typed::Refused;
    }
    text[static_cast<size_t>(part) + 1] = run.back();
    take(text);
    return Typed::Full;
}

std::vector<Field::Piece> ColorField::pieces(bool) const
{
    std::vector<Piece> all = {{"#", 0, 0}};
    const std::string text = has_value() ? as_text() : std::string(9, '-');
    const int on = focused_stop() >= 0 ? dialed() : -1;
    for (int i = 0; i < parts(); i++) {         // Eight are close, so the mark gets room from the others
        const int pad = !_options.alpha ? 8 : on < 0 ? 5 : i == on ? 13 : 3;
        all.push_back({text.substr(static_cast<size_t>(i) + 1, 1), i, 1, 1, true, false, pad});
    }
    return all;
}

std::string ColorField::note() const
{
    static const char *const names[] = {"red", "green", "blue"};
    const int alpha = colour::percent_of(colour::alpha_of(_rgba));
    if (focused_stop() >= 0 && dialed() < 6) {
        return word(names[dialed() / 2]);
    }
    return _options.alpha && has_value() ? word("alpha_percent", {{"n", std::to_string(alpha)}}) : "";
}

// One bit can't show the colour, and the text beside it already says it. What it can show is how much of it there is.
int ColorField::aside() const
{
    const Theme &t = theme();
    return t.skin.one_bit() && !_options.alpha ? 0 : t.metrics.tiny ? 12 : t.px(54);
}

void ColorField::paint_aside(Painter &p, Box box, uint32_t ground)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int side = tiny ? 9 : t.px(44);
    const Box swatch = {box.x + (tiny ? 2 : 0), box.y + (box.h - side) / 2, side, side};
    const int round = LV_MIN(t.control_radius(side), t.px(12));
    if (has_value()) {
        paint_swatch(p, swatch, round, _rgba, ground, false);
    } else {                        // No colour, and not one that can't be seen
        p.frame(swatch, round, readable(t.colors().outline, ground, 3), tiny ? 1 : LV_MAX(2, t.stroke()));
    }
}

Ref<ColorField> color_field(lv_obj_t *parent, ColorFieldOptions options)
{
    return make_field<ColorField>(parent, std::move(options));
}

// --- ColorTracks --------------------------------------------------------------------------------------------------

ColorTracks::ColorTracks(lv_obj_t *parent, std::string id, std::string label, int width) : Component(parent, std::move(id), std::move(label))
{
    set_width(width);
    set_touchable(true);
}

void ColorTracks::parts_changed()
{
    if (held() && !can_use(stage()->focused_stop())) {
        stage()->let_go();
    }
}

int ColorTracks::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

int ColorTracks::row() const
{
    return sizes::TRACK_ROW.of(theme());
}

Extent ColorTracks::measure(int width)
{
    return {width == NATURAL ? theme().metrics.column() : width, head() + stops() * row()};
}

Box ColorTracks::row_box(int track) const
{
    return Box{0, head() + track * row(), bounds().w, row()}.inset(0, theme().metrics.tiny ? 0 : theme().px(3));
}

std::optional<Component::PartMark> ColorTracks::part_mark(const std::string &part) const
{
    for (int i = 0; i < stops(); i++) {
        if (part == part_name(i)) {
            return mark_of(i);
        }
    }
    return {};
}

int ColorTracks::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), theme().px(16));
}

Box ColorTracks::track_box(int track) const
{
    const Theme &t = theme();
    const bool letters = !letter_of(0).empty();
    const Box box = row_box(track);
    const int high = sizes::TRACK_HEIGHT.of(t), side = sizes::TRACK_SIDE.of(t);
    const int before = letters ? text_width(t.body(), "G") + side : 0, after = letters ? text_width(t.fonts.small, "000%") + side : 0;
    return {side + before, box.cy() - high / 2, box.w - 2 * side - before - after, high};
}

void ColorTracks::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int side = tiny ? 0 : t.px(12);
    const uint32_t ink = t.colors().background.on;
    if (const int high = head()) {
        const int wide = text_width(t.body(), words());
        p.text(t.body(), words(), {side, 0, bounds().w - 2 * side, high}, Align::Right, ink);
        p.text(t.body(), label(), {side, 0, bounds().w - wide - 2 * side - t.metrics.gap, high}, Align::Left, ink);
    }
    for (int i = 0; i < stops(); i++) {
        const Box box = track_box(i), all = row_box(i);
        paint_whole_part(p, can_use(i), all, [&] {
            if (const std::string letter = letter_of(i); !letter.empty()) {
                const std::string number = std::to_string(value_of(i));
                p.text(t.body(), letter, {tiny ? 1 : side, all.y, box.x, all.h}, Align::Left, ink);
                p.text(t.fonts.small, number, {box.right(), all.y, bounds().w - box.right() - (tiny ? 1 : side), all.h}, Align::Right, ink);
            }
            paint_track(p, box, i);
            const lv_point_t at = band_point(t, box, static_cast<float>(value_of(i)) / static_cast<float>(most_of(i)));
            paint_handle(p, at.x, at.y, sizes::TRACK_HANDLE.of(t), fill_of(i), false);
        });
    }
}

int ColorTracks::turned_to(int track, int by) const
{
    const int most = most_of(track);
    return circles(track) ? turned_by(value_of(track), by, most + 1) : static_cast<int>(LV_CLAMP(static_cast<int64_t>(0), static_cast<int64_t>(value_of(track)) + by, static_cast<int64_t>(most)));
}

void ColorTracks::turned(int steps)
{
    const int track = on();
    put(track, turned_to(track, steps * notch_of(track)));
}

bool ColorTracks::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _grip = -1;
        for (int i = 0; i < stops(); i++) {
            _grip = row_box(i).contains(touch.x, touch.y) ? i : _grip;
        }
    } else if (touch.phase == Touch::Drag && _grip >= 0 && LV_ABS(touch.dx) >= LV_ABS(touch.dy)) {
        if (!can_use(_grip)) {
            return false;
        }
        if (!take_dial(_grip, true) || _grip < 0 || _grip >= stops()) {
            return true;
        }
        const Box box = track_box(_grip);
        finger_has(_grip);
        put(_grip, to_whole(band_share(theme(), box, touch.x, box.cy()) * static_cast<float>(most_of(_grip))));
        return true;
    }
    return false;
}

void ColorTracks::tapped(int x, int y)
{
    Component::tapped(x, y);
    for (int i = 0; i < stops() && has_dial(); i++) {
        const Box box = track_box(i);
        if (can_use(i) && row_box(i).contains(x, y) && x >= box.x - box.h / 2 && x <= box.right() + box.h / 2) {
            put(i, to_whole(band_share(theme(), box, x, box.cy()) * static_cast<float>(most_of(i))));
            return;             // It may be gone
        }
    }
}

Result ColorTracks::perform_track(int track, const Operation &operation)
{
    if (operation.op == Op::Nudge) {
        const int to = turned_to(track, operation.delta);
        if (to == value_of(track)) {
            return Result::NoEffect;
        }
        put(track, to);
        return Result::Done;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!(operation.value >= 0 && operation.value <= static_cast<float>(most_of(track)))) {
        return Result::BadArguments;
    }
    put(track, to_whole(operation.value));
    return Result::Done;
}

// --- AlphaSlider --------------------------------------------------------------------------------------------------

AlphaSlider::AlphaSlider(lv_obj_t *parent, AlphaSliderOptions options)
    : ColorTracks(parent, options.id.empty() && options.label.empty() ? "alpha" : options.id, options.label, options.width), _options(std::move(options))
{
    _options.value = LV_CLAMP(0, _options.value, 100);
}

void AlphaSlider::set_value(int percent)
{
    if (waits(0, [this, percent] { set_value(percent); })) {
        return;
    }
    _options.value = LV_CLAMP(0, percent, 100);
    invalidate();
    changed();
}

void AlphaSlider::set_color(uint32_t rgb)
{
    _options.color = rgb;
    invalidate();
}

void AlphaSlider::put(int, int value)
{
    if (value != _options.value) {
        _options.value = LV_CLAMP(0, value, 100);
        invalidate();
        changed();
        outdated();
        call(_options.on_change, value);
    }
}

void AlphaSlider::paint_track(Painter &p, Box box, int) const
{
    paint_band(p, box, {{_options.color}, true});
}

uint32_t AlphaSlider::fill_of(int) const
{
    return colour::over(colour::with_alpha(_options.color, colour::alpha_at(_options.value)), chequer(false));
}

void AlphaSlider::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Range);
    one.label = one.label.empty() ? word("alpha") : one.label;
    one.value = static_cast<float>(_options.value);
    one.unit = "%";
    to.push_back(std::move(one));
}

// "40" or "40%". -1 for anything else
static int percent_in(const std::string &text)
{
    const size_t digits = text.size() - (!text.empty() && text.back() == '%' ? 1 : 0);
    int value = digits ? 0 : 101;
    for (size_t i = 0; i < digits && value <= 100; i++) {
        value = text[i] >= '0' && text[i] <= '9' ? value * 10 + (text[i] - '0') : 101;
    }
    return value > 100 ? -1 : value;
}

Reason AlphaSlider::why_not(const std::string &text) const
{
    return percent_in(text) < 0 ? because("not_a_percentage") : Reason{};
}

Result AlphaSlider::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Set && !operation.option.empty()) {
        const int value = percent_in(operation.option);
        if (value < 0) {
            return Result::BadArguments;
        }
        put(0, value);
        return Result::Done;
    }
    return perform_track(0, operation);
}

Ref<AlphaSlider> alpha_slider(lv_obj_t *parent, AlphaSliderOptions options)
{
    return make_with<AlphaSlider>(parent, std::move(options));
}

// --- Channels -----------------------------------------------------------------------------------------------------

Channels::Channels(lv_obj_t *parent, ChannelsOptions options)
    : ColorTracks(parent, options.id.empty() && options.label.empty() ? "color" : options.id, options.label, options.width), _options(std::move(options))
{
    set_value(_options.value);
    _parts = split(_rgba);
}

Channels::Parts Channels::split(uint32_t rgba) const
{
    const uint32_t rgb = colour::rgb_of(rgba);
    if (_options.space == ColorSpace::Rgb) {
        return {static_cast<float>(rgb >> 16 & 255), static_cast<float>(rgb >> 8 & 255), static_cast<float>(rgb & 255)};
    }
    if (_options.space == ColorSpace::Hsv) {
        const colour::Hsv hsv = colour::to_hsv(rgb);
        return {hsv.h, 100 * hsv.s, 100 * hsv.v};
    }
    const colour::Hsl hsl = colour::to_hsl(rgb);
    return {hsl.h, 100 * hsl.s, 100 * hsl.l};
}

// What the app says it is. A track that a finger has goes by the finger, and what this says waits until that is up
void Channels::be(uint32_t rgba)
{
    Parts now = split(rgba);
    int track = 0;
    while (track < 4 && !has_finger(track)) {
        track++;
    }
    if (waits(track, [this, rgba] { rgba != _rgba ? be(rgba) : void(); })) {
        // One colour is the value of all of them. If it is the same as now but for this one, it says nothing new of the others: it may be what the app was told a moment ago, and read from a colour these would come out a little different
        bool nothing_new = track == 3 && colour::rgb_of(rgba) == colour::rgb_of(_rgba);
        for (int i = 0; track < 3 && !nothing_new && i <= most_of(track) && colour::alpha_of(rgba) == colour::alpha_of(_rgba); i++) {
            Parts one = _parts;
            one[static_cast<size_t>(track)] = static_cast<float>(i);
            nothing_new = color_of(one) == colour::rgb_of(rgba);
        }
        if (nothing_new) {
            return;
        }
        if (track < 3) {
            now[static_cast<size_t>(track)] = _parts[static_cast<size_t>(track)];
        }
        _rgba = track == 3 ? colour::with_alpha(colour::rgb_of(rgba), colour::alpha_of(_rgba)) : colour::with_alpha(color_of(now), colour::alpha_of(rgba));
    } else {
        _rgba = rgba;
    }
    _parts = now;
    invalidate();
    changed();
}

uint32_t Channels::color_of(const std::array<float, 3> &parts) const
{
    switch (_options.space) {
    case ColorSpace::Hsv: return colour::from_hsv({parts[0], parts[1] / 100, parts[2] / 100});
    case ColorSpace::Hsl: return colour::from_hsl({parts[0], parts[1] / 100, parts[2] / 100});
    default: return static_cast<uint32_t>(lroundf(parts[0])) << 16 | static_cast<uint32_t>(lroundf(parts[1])) << 8 | static_cast<uint32_t>(lroundf(parts[2]));
    }
}

bool Channels::set_value(const std::string &text)
{
    uint32_t rgba = 0;
    colour::Form form = colour::Form::Rgb;
    if (!colour::parse(text, rgba, &form) || (colour::has_alpha(form) && !_options.alpha)) {
        return false;
    }
    if (rgba != _rgba) {                // The same one may be written by other parts, such as a hue that black doesn't have
        be(rgba);
    } else {
        for (const int track : {0, 1, 2, 3}) {
            outdated(track);            // It is what the finger says
        }
    }
    return true;
}

int Channels::value_of(int track) const
{
    if (track == 3) {
        return colour::percent_of(colour::alpha_of(_rgba));
    }
    const int value = to_whole(_parts[static_cast<size_t>(track)]);
    return circles(track) && value > most_of(track) ? 0 : value;
}

int Channels::most_of(int track) const
{
    return track == 3 ? 100 : _options.space == ColorSpace::Rgb ? 255 : track ? 100 : 359;
}

int Channels::notch_of(int track) const
{
    return _options.step > 0 ? _options.step : track == 3 ? 2 : _options.space == ColorSpace::Rgb ? 5 : track ? 2 : 4;
}

void Channels::put(int track, int value)
{
    if (value == value_of(track)) {
        return;
    }
    outdated(track);
    if (track == 3) {
        _rgba = colour::with_alpha(colour::rgb_of(_rgba), colour::alpha_at(value));
    } else {
        _parts[static_cast<size_t>(track)] = static_cast<float>(value);
        _rgba = colour::with_alpha(color_of(_parts), colour::alpha_of(_rgba));
    }
    invalidate();
    changed();
    call(_options.on_change, this->value(), _rgba);
}

std::string Channels::letter_of(int track) const
{
    return letter_for(part_name(track), word(std::string(word_of(track)) + "_letter"));
}

// The id of its word
const char *Channels::word_of(int track) const
{
    static const char *const names[][4] = {{"red", "green", "blue", "alpha"}, {"hue", "saturation", "color_value", "alpha"}, {"hue", "saturation", "lightness", "alpha"}};
    return names[static_cast<int>(_options.space)][track];
}

// The colours that turning it would give, as the others are now. Those are at equal distances on a straight line
void Channels::paint_track(Painter &p, Box box, int track) const
{
    if (track == 3) {
        paint_band(p, box, {{colour::rgb_of(_rgba)}, true});
        return;
    }
    if (circles(track)) {
        paint_band(p, box, hue_band());
        return;
    }
    Band band;
    const int middle = _options.space == ColorSpace::Hsl && track == 2 ? 1 : 0;
    for (int i = 0; i <= 1 + middle; i++) {
        std::array<float, 3> parts = _parts;
        parts[static_cast<size_t>(track)] = static_cast<float>(most_of(track) * i) / static_cast<float>(1 + middle);
        band.colors.push_back(color_of(parts));
    }
    paint_band(p, box, band);
}

uint32_t Channels::fill_of(int track) const
{
    return track == 3 ? colour::over(_rgba, chequer(false)) : circles(track) ? colour::from_hsv({_parts[0], 1, 1}) : colour::rgb_of(_rgba);
}

std::string Channels::part_name(int track) const
{
    const std::string name = track >= 0 && track < stops() ? word_of(track) : "";
    return name == "lightness" ? "light" : name == "color_value" ? "value" : name;
}

void Channels::describe(std::vector<Affordance> &to) const
{
    for (int i = 0; i < stops(); i++) {
        Affordance one = about(Kind::Range);
        const std::string name = word_of(i);
        one.id += "-" + part_name(i);
        say_off(one, part_name(i));
        one.label = word("label_and_part", {{"label", one.label.empty() ? word("color") : one.label}, {"part", heard_name(part_name(i), word("part_" + name))}});
        one.value = static_cast<float>(value_of(i));
        one.max = static_cast<float>(most_of(i));
        one.unit = i == 3 || (i && _options.space != ColorSpace::Rgb) ? "%" : circles(i) ? "\xC2\xB0" : "";
        to.push_back(std::move(one));
    }
}

// With a colour as text, any of them sets all
Result Channels::perform(const std::string &which, const Operation &operation)
{
    if (operation.op == Op::Set && !operation.option.empty()) {
        const uint32_t before = _rgba;
        uint32_t rgba = 0;
        if (operation.option[0] != '#' || why_not(operation.option) || !colour::parse(operation.option, rgba)) {
            return Result::BadArguments;
        }
        const Parts parts = split(rgba);
        for (int i = 0; i < stops(); i++) {             // Not by way of all of them either
            if (!can_use(i) && value_of(i) != (i == 3 ? colour::percent_of(colour::alpha_of(rgba)) : to_whole(parts[static_cast<size_t>(i)]))) {
                return Result::NoEffect;
            }
        }
        set_value(operation.option);
        if (_rgba != before) {
            call(_options.on_change, value(), _rgba);
        }
        return Result::Done;
    }
    std::vector<Affordance> own;
    describe(own);
    for (int i = 0; i < stops(); i++) {
        if (own[static_cast<size_t>(i)].id == which) {
            return perform_track(i, operation);
        }
    }
    return Result::Unknown;
}

Ref<Channels> channels(lv_obj_t *parent, ChannelsOptions options)
{
    return make_with<Channels>(parent, std::move(options));
}

// --- Swatches -----------------------------------------------------------------------------------------------------

Swatches::Swatches(lv_obj_t *parent, SwatchesOptions options) : Component(parent, options.id.empty() && options.label.empty() ? "swatches" : options.id, options.label), _options(std::move(options))
{
    for (Swatch &one : _options.colors) {
        uint32_t rgba = 0;
        if (colour::parse(one.color, rgba) && find(rgba) < 0) {
            _all.push_back({rgba, std::move(one.name)});
        }
    }
    _fixed = stops();
    choose(_options.value);
    set_width(_options.width);
    set_touchable(true);
}

void Swatches::rearrange(const std::vector<One> &before)
{
    const auto now = [&](int index) { return index >= 0 && index < static_cast<int>(before.size()) ? find(before[static_cast<size_t>(index)].rgba) : -1; };
    _chosen = now(_chosen);
    resize();
    stage()->rearranged(*this, now);
}

void Swatches::set_colors(std::vector<Swatch> colors)
{
    const std::vector<One> before = std::exchange(_all, {}), last(before.begin() + _fixed, before.end());
    for (Swatch &one : colors) {
        uint32_t rgba = 0;
        if (colour::parse(one.color, rgba) && find(rgba) < 0) {
            _all.push_back({rgba, std::move(one.name)});
        }
    }
    _fixed = stops();
    for (const One &one : last) {
        if (find(one.rgba) < 0) {
            _all.push_back(one);
        }
    }
    rearrange(before);
}

int Swatches::find(uint32_t rgba) const
{
    for (size_t i = 0; i < _all.size(); i++) {
        if (_all[i].rgba == rgba) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool Swatches::choose(const std::string &text)
{
    uint32_t rgba = 0;
    const int index = colour::parse(text, rgba) ? find(rgba) : -1;
    if (index < 0 && !text.empty()) {
        return false;
    }
    _chosen = index;
    invalidate();
    changed();
    return true;
}

Reason Swatches::why_not(const std::string &text) const
{
    uint32_t rgba = 0;
    return text.empty() ? Reason{} : !colour::parse(text, rgba) ? because("not_a_color") : find(rgba) < 0 ? because("not_there") : Reason{};
}

bool Swatches::use(const std::string &text)
{
    uint32_t rgba = 0;
    if (!colour::parse(text, rgba)) {
        return false;
    }
    if (find(rgba) < 0) {
        if (_options.remember <= 0) {
            _chosen = -1;           // Nothing here is that colour
            invalidate();
            changed();
            return true;
        }
        const std::vector<One> before = _all;
        _all.insert(_all.begin() + _fixed, {rgba, {}});
        _all.resize(LV_MIN(_all.size(), static_cast<size_t>(_fixed + _options.remember)));
        rearrange(before);
    }
    return choose(text);
}

std::vector<std::string> Swatches::remembered() const
{
    std::vector<std::string> last;
    for (size_t i = static_cast<size_t>(_fixed); i < _all.size(); i++) {
        last.push_back(color_text(_all[i].rgba));
    }
    return last;
}

int Swatches::gap() const
{
    return sizes::SWATCH_GAP.of(theme());
}

int Swatches::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

// One bit writes the colour into it, so it needs room for that
Extent Swatches::cell() const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    if (!t.skin.one_bit()) {
        const int side = sizes::SWATCH.of(t);
        return {side, side};
    }
    bool clear = false;
    for (const One &one : _all) {
        clear = clear || colour::alpha_of(one.rgba) != 255;
    }
    return {text_width(t.fonts.small, clear ? "#dddddddd" : "#dddddd") + (tiny ? 4 : t.px(16)), tiny ? 13 : t.px(48)};
}

int Swatches::columns(int width) const
{
    return LV_MAX(1, (width + gap()) / (cell().w + gap()));
}

Extent Swatches::measure(int width)
{
    const Extent one = cell();
    const int last = stops() - _fixed;
    if (width == NATURAL) {
        width = LV_MIN(theme().metrics.column(), LV_MAX(_fixed, LV_MAX(last, 1)) * (one.w + gap()) - gap());
    }
    const int lines = rows(_fixed, width) + rows(last, width);
    return {width, head() + LV_MAX(0, lines * (one.h + gap()) - gap()) + (last && _fixed ? gap() : 0)};
}

// The last ones begin a row, with a line before it
Box Swatches::stop_box(int stop) const
{
    const Extent one = cell();
    const int width = bounds().w, in_row = columns(width), first = rows(_fixed, width);
    const bool last = stop >= _fixed;
    const int at = last ? stop - _fixed : stop, row = at / in_row + (last ? first : 0), all = LV_MIN(in_row, LV_MAX(_fixed, stops() - _fixed));
    const int left = (width - all * (one.w + gap()) + gap()) / 2;
    return {left + at % in_row * (one.w + gap()), head() + row * (one.h + gap()) + (last && _fixed ? gap() : 0), one.w, one.h};
}

int Swatches::stop_radius(int stop) const
{
    return LV_MIN(theme().control_radius(stop_box(stop).h), stop_box(stop).h / 2);
}

void Swatches::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    if (const int high = head()) {
        p.text(t.body(), label(), {tiny ? 0 : t.px(4), 0, bounds().w - (tiny ? 0 : 2 * t.px(4)), high}, Align::Left, t.colors().background.on);
    }
    if (_fixed && stops() > _fixed) {
        const Box first = stop_box(_fixed);
        p.rect({0, first.y - gap(), bounds().w, tiny ? 1 : LV_MAX(1, t.px(2))}, 0, bit ? 0xFFFFFF : t.colors().outline);
    }
    for (int i = 0; i < stops(); i++) {
        const uint32_t rgba = _all[static_cast<size_t>(i)].rgba;
        const Box box = stop_box(i);
        const int inset = !tiny && pressed_stop() == i && (state() & PRESSED) ? t.px(3) : 0;
        if (bit && i == _chosen) {              // The other way around
            p.rect(box, 0, 0xFFFFFF);
            p.text(t.fonts.small, color_text(rgba), box, Align::Center, 0x000000);
            continue;
        }
        paint_swatch(p, box.inset(inset), stop_radius(i), rgba, behind());
        if (i == _chosen) {
            const uint32_t ink = colour::ink_on(colour::over(rgba, 0xCCCCCC));
            p.icon(icons::check, box.cx(), box.cy(), tiny ? 9 : t.icon(Size::Small), ink, 1.4f);
        }
    }
}

void Swatches::activate(int stop)
{
    if (stop >= 0 && stop < stops() && stop != _chosen) {
        _chosen = stop;
        invalidate();
        changed();
        call(_options.on_change, value(), _all[static_cast<size_t>(stop)].rgba);
    }
}

void Swatches::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    one.label = one.label.empty() ? word("colors") : one.label;
    for (int i = 0; i < stops(); i++) {
        const One &color = _all[static_cast<size_t>(i)];
        const std::string text = color_text(color.rgba);
        one.items.push_back({text.substr(1), color.name.empty() ? text : color.name, i == _chosen});
    }
    one.total = stops();
    one.focused = focused_stop() >= 0 && focused_stop() < stops() ? focused_stop() : _chosen;
    to.push_back(std::move(one));
}

Result Swatches::perform(const std::string &, const Operation &operation)
{
    const int now = focused_stop() >= 0 && focused_stop() < stops() ? focused_stop() : _chosen;
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = stops() ? moved_by(now, operation, stops()) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        stage()->turn_to(this, to);
        changed();
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (stops() == 0) {
        return Result::NoEffect;
    }
    uint32_t rgba = 0;
    const int at = operation.option.empty() ? now : colour::parse(operation.option, rgba) ? find(rgba) : -1;
    if (at < 0) {
        return Result::UnknownOption;
    }
    activate(at);
    return Result::Done;
}

Ref<Swatches> swatches(lv_obj_t *parent, SwatchesOptions options)
{
    return make_with<Swatches>(parent, std::move(options));
}

// --- ColorWell ----------------------------------------------------------------------------------------------------

ColorWell::ColorWell(lv_obj_t *parent, ColorWellOptions options) : Component(parent, options.id.empty() && options.label.empty() ? "color" : options.id, options.label), _options(std::move(options))
{
    set_value(_options.value);
    set_width(_options.width);
    set_touchable(true);
}

bool ColorWell::set_value(const std::string &text)
{
    uint32_t rgba = 0;
    colour::Form form = colour::Form::Rgb;
    if (!colour::parse(text, rgba, &form) || (colour::has_alpha(form) && !_options.alpha)) {
        return false;
    }
    _rgba = rgba;
    if (_picker) {
        _picker->set_rgba(rgba);
    }
    invalidate();
    changed();
    return true;
}

void ColorWell::picked(uint32_t rgba)
{
    if (rgba != _rgba) {
        _rgba = rgba;
        invalidate();
        _by_hand = true;
        changed();
        _by_hand = false;
        call(_options.on_change, value(), _rgba);
    }
}

// Whoever closed it: what a person set there is what they want by then
void ColorWell::closed()
{
    if (can_be_used() && _begun.other()) {
        const Busy busy(*this);
        _begun.at(value());
        call(_options.on_done, value(), _rgba);
    }
}

void ColorWell::open()
{
    if (_picker || !obj()) {
        return;
    }
    const Ref<ColorWell> self(this);
    const Busy busy(*this);
    Stage &on = *stage();
    const bool tiny = theme().metrics.tiny;
    const Ref<Sheet> over = sheet(on, {_options.layout == ColorLayout::Sliders || tiny ? std::string() : label(), id() + "-sheet"});
    if (!over || !obj()) {
        return;                     // What it covers has let go, and that took all of this away
    }
    _begun.at(value());
    over->on_closed([self] {
        if (self) {
            self->closed();
        }
    });
    ColorOptions options;
    options.label = _options.layout == ColorLayout::Sliders ? label() : "";
    options.id = id() + "-picker";
    options.saturation = 100;
    options.alpha = _options.alpha ? 100 : -1;
    options.layout = _options.layout;
    options.size = _options.layout == ColorLayout::Sliders || tiny ? 0 : theme().px(300);
    options.on_rgba = [self](uint32_t rgba) {
        if (self && self->can_be_used()) {
            const Busy busy(*self);
            self->picked(rgba);
        }
    };
    _picker = color_picker(over->content(), std::move(options));
    _picker->set_rgba(_rgba);
    ButtonOptions done;
    done.label = word("done");
    done.id = id() + "-done";
    done.size = Size::Small;
    done.on_press = [over] {
        if (over) {
            over->close();
        }
    };
    button(over->content(), std::move(done));
    over->opened_by(*this);
    on.focus(_picker.get(), 0, true);       // What it was opened for
}

Extent ColorWell::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, t.control(Size::Medium) + (t.metrics.tiny ? 0 : t.px(4))};
}

int ColorWell::stop_radius(int) const
{
    return LV_MIN(theme().card_radius(), theme().control_radius(bounds().h));
}

void ColorWell::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int pad = tiny ? 2 : t.px(18), gap = tiny ? 3 : t.px(12);
    if (state() & PRESSED) {
        p.rect(bounds(), stop_radius(0), row_pressed(t, behind()));
    }
    const int wide = t.skin.one_bit() ? text_width(t.fonts.small, color_words(_rgba)) + (tiny ? 4 : t.px(20)) : tiny ? 16 : t.px(64), high = bounds().h - (tiny ? 2 : 2 * t.px(12));
    const Box swatch = {bounds().w - pad - wide, (bounds().h - high) / 2, wide, high};
    paint_swatch(p, swatch, LV_MIN(t.control_radius(high), t.px(14)), _rgba, behind());
    p.text(t.body(), label(), {pad, 0, swatch.x - pad - gap, bounds().h}, Align::Left, t.colors().background.on);
}

void ColorWell::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.label = word("label_and_value", {{"label", one.label.empty() ? word("color") : one.label}, {"value", value()}});
    to.push_back(std::move(one));
}

Result ColorWell::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Set || (operation.op == Op::Invoke && !operation.option.empty())) {
        const uint32_t before = _rgba;
        if (!set_value(operation.option)) {
            return Result::BadArguments;
        }
        const Ref<ColorWell> self(this);
        const uint32_t said = _rgba;
        if (_rgba != before) {
            call(_options.on_change, value(), _rgba);
        }
        if (self && _rgba == said) {            // Else it is what the app answered
            _begun.at(value());
            call(_options.on_done, value(), _rgba);
        }
        return Result::Done;
    }
    if (operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    open();
    return Result::Done;
}

Ref<ColorWell> color_well(lv_obj_t *parent, ColorWellOptions options)
{
    return make_with<ColorWell>(parent, std::move(options));
}

} // namespace arx
