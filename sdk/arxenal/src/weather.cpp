#include "../weather.hpp"
#include "../picking.hpp"
#include "../series.hpp"

#include <cmath>

namespace arx {

static constexpr float ARC_START = 225, ARC_SWEEP = 270;

// --- Thermometer --------------------------------------------------------------------------------------------------

Thermometer::Thermometer(lv_obj_t *parent, ThermometerOptions options) : Measured(parent, "thermometer", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.value)
{
}

void Thermometer::set(Maybe value, Maybe feels)
{
    _options.value = value;
    _options.feels = feels;
    _at.go(value, theme().normal());
    resize();
}

std::string Thermometer::text(const Maybe &value) const
{
    return value ? written(*value, measures::unit_at(Quantity::Temperature, static_cast<int>(_options.unit)), _options.step) : std::string();
}

std::string Thermometer::note() const
{
    return zone() ? sentence(zone_words(*zone())) : std::string();
}

std::string Thermometer::aside() const
{
    return _options.value && _options.feels ? word("feels_like", {{"value", text(_options.feels)}}) : std::string();
}

std::string Thermometer::says() const
{
    return _options.value ? joined({text(_options.value), zone() ? zone_words(*zone()) : std::string(), aside()}) : std::string();
}

void Thermometer::paint_picture(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int bulb = (box.h - 2) / 2, high = tiny ? 5 : t.px(18), cy = box.cy(), left = box.x + bulb, line = tiny ? 1 : t.px(3);
    const uint32_t edge = bit ? 0xFFFFFF : readable(t.colors().outline, behind(), 2), color = color_of(zone() ? zone()->tone : _options.tone);
    // The glass, around the bulb and the tube, and then what is in it
    p.disc(left, cy, bulb, edge);
    p.rect({left, cy - high / 2, box.right() - left, high}, high / 2, edge);
    p.disc(left, cy, bulb - line, behind());
    p.rect({left, cy - high / 2 + line, box.right() - left - line, high - 2 * line}, high / 2 - line, behind());
    const int inside = LV_MAX(1, high - 4 * line), start = left + bulb - line, wide = box.right() - 3 * line - start;
    if (_at.known()) {
        p.disc(left, cy, LV_MAX(1, bulb - 2 * line), color);
        p.rect({left, cy - inside / 2, start - left + static_cast<int>(series::share_of(_at.now(), _options.min, _options.max) * static_cast<float>(wide)), inside}, inside / 2, color);
    }
    if (!tiny) {                                        // A mark for every tenth of it
        for (int i = 1; i < 10; i++) {
            p.rect({start + wide * i / 10, cy + high / 2 + t.px(3), LV_MAX(1, t.px(2)), t.px(i % 5 ? 5 : 8)}, 0, edge);
        }
    }
}

Ref<Thermometer> thermometer(lv_obj_t *parent, ThermometerOptions options)
{
    return make<Thermometer>(parent, std::move(options));
}

// --- Hygrometer ---------------------------------------------------------------------------------------------------

std::vector<Zone> humidity_zones()
{
    return {{0, 30, "dry", Tone::Warning}, {30, 60, "comfortable", Tone::Success}, {60, 101, "humid", Tone::Warning}};
}

Hygrometer::Hygrometer(lv_obj_t *parent, HygrometerOptions options) : Measured(parent, "hygrometer", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.value)
{
}

void Hygrometer::set(Maybe value, Maybe temperature)
{
    _options.value = value;
    _options.temperature = temperature;
    _at.go(value, theme().normal());
    resize();
}

Maybe Hygrometer::dew_point() const
{
    return _options.value && _options.temperature ? air::dew_point(*_options.temperature, *_options.value) : std::nullopt;
}

std::string Hygrometer::value_text() const
{
    return _options.value ? number_text(measures::rounded(*_options.value, 1), 1, "%") : std::string();
}

std::string Hygrometer::note() const
{
    return zone() ? sentence(zone_words(*zone())) : std::string();
}

std::string Hygrometer::aside() const
{
    const Maybe point = dew_point();
    return point ? word("dew_point", {{"value", written(*point, measures::unit_at(Quantity::Temperature, static_cast<int>(_options.unit)), 0)}}) : std::string();
}

std::string Hygrometer::says() const
{
    return _options.value ? joined({value_text(), zone() ? zone_words(*zone()) : std::string(), aside()}) : std::string();
}

void Hygrometer::paint_picture(Painter &p, Box box)
{
    paint_zones(p, box, _options.zones, [](float value) { return value / 100; }, _at.known(), _at.now() / 100, zone() ? zone()->tone : Tone::Primary);
}

Ref<Hygrometer> hygrometer(lv_obj_t *parent, HygrometerOptions options)
{
    return make<Hygrometer>(parent, std::move(options));
}

// --- Barometer ----------------------------------------------------------------------------------------------------

// Between two tenths, as the change counts to a tenth
std::vector<Zone> pressure_trends()
{
    return {{-1000, -6.05f, "falling_very_rapidly", Tone::Danger}, {-6.05f, -3.55f, "falling_quickly", Tone::Warning}, {-3.55f, -1.55f, "falling", Tone::Neutral}, {-1.55f, -0.05f, "falling_slowly", Tone::Neutral}, {-0.05f, 0.05f, "steady", Tone::Neutral},
            {0.05f, 1.55f, "rising_slowly", Tone::Neutral}, {1.55f, 3.55f, "rising", Tone::Neutral}, {3.55f, 6.05f, "rising_quickly", Tone::Warning}, {6.05f, 1000, "rising_very_rapidly", Tone::Danger}};
}

Barometer::Barometer(lv_obj_t *parent, BarometerOptions options) : Faced(parent, "barometer", {}, options.label, options.age, options.width, options.size), _options(std::move(options)), _at(*this, _options.value)
{
}

void Barometer::set(Maybe value)
{
    _options.value = value;
    _at.go(value, theme().slow());
    resize();
}

void Barometer::set_samples(std::vector<measures::Sample> samples)
{
    _options.samples = std::move(samples);
    resize();
}

Maybe Barometer::change() const
{
    return measures::change(_options.samples, HOURS * 3600);
}

std::string Barometer::text(float value, bool exact) const
{
    const Unit &unit = measures::unit_at(Quantity::Pressure, static_cast<int>(_options.unit));
    return written(value, unit, exact ? unit.step / 10 : _options.step);
}

std::string Barometer::trend() const
{
    const Maybe change = this->change();
    if (!change) {
        return {};
    }
    const float by = measures::rounded(*change, 0.1f);
    const Zone *zone = zone_at(_options.trends, by);
    return joined({zone ? zone_words(*zone) : std::string(), by == 0 ? std::string() : word("in_hours", {{"change", text(fabsf(by), true)}, {"n", std::to_string(HOURS)}})});
}

std::string Barometer::says() const
{
    return _options.value ? joined({text(*_options.value, false), trend()}) : std::string();
}

std::string Barometer::caption() const
{
    return _options.value ? sentence(trend()) : sentence(word("not_known"));
}

void Barometer::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int radius = box.w / 2 - 1, cx = box.cx(), cy = box.cy(), line = tiny ? 1 : t.px(3);
    const uint32_t edge = bit ? 0xFFFFFF : readable(colors.outline, behind(), 2);
    p.circle(cx, cy, radius, line, edge);
    const auto angle = [&](float value) { return ARC_START + ARC_SWEEP * series::share_of(value, _options.min, _options.max); };
    const int marks = tiny ? 5 : 20;
    for (int i = 0; i <= marks; i++) {
        const float a = ARC_START + ARC_SWEEP * static_cast<float>(i) / static_cast<float>(marks);
        const int outer = radius - line - (tiny ? 1 : t.px(6)), inner = outer - (tiny ? 2 : t.px(i % 5 ? 7 : 15));
        p.line(circle_x(cx, static_cast<float>(outer), a), circle_y(cy, static_cast<float>(outer), a), circle_x(cx, static_cast<float>(inner), a), circle_y(cy, static_cast<float>(inner), a), tiny ? 1 : t.px(i % 5 ? 2 : 4), readable(colors.muted, behind(), 3), false);
    }
    const Maybe change = this->change();
    if (_at.known()) {
        const float far = static_cast<float>(radius - line - (tiny ? 3 : t.px(18)));
        if (change && !tiny) {                          // Where the needle was three hours ago
            const float a = angle(*_options.value - *change);
            p.line(circle_x(cx, far * 0.55f, a), circle_y(cy, far * 0.55f, a), circle_x(cx, far, a), circle_y(cy, far, a), t.px(3), edge, false);
        }
        const float a = angle(_at.now()), back = far * 0.16f;
        const int hub = tiny ? 2 : t.px(9);
        const uint32_t needle = color_of(Tone::Primary);
        p.line(circle_x(cx, -back, a), circle_y(cy, -back, a), circle_x(cx, far, a), circle_y(cy, far, a), tiny ? 1 : t.px(5), needle);
        p.disc(cx, cy, hub, needle);
        p.disc(cx, cy, hub / 2, behind());
    }
    const Zone *zone = change ? zone_at(_options.trends, measures::rounded(*change, 0.1f)) : nullptr;
    const std::string value = _options.value ? text(*_options.value, false) : "--";
    const Face &face = tiny ? t.fonts.small : text_width(t.fonts.title, value) < box.w * 56 / 100 ? t.fonts.title : t.fonts.text;
    const int low = cy + radius * (tiny ? 40 : 46) / 100, wide = box.w * (tiny ? 86 : 62) / 100;
    if (tiny) {
        p.rect({cx - wide / 2, low, wide, face.cap + 1}, 0, behind());
        p.text(face, _options.value ? value.substr(0, value.find(' ')) : value, {cx - wide / 2, low, wide, face.cap}, Align::Center, _options.value ? ink() : muted());
        return;
    }
    p.text(face, value, {cx - wide / 2, low, wide, face.cap}, Align::Center, _options.value ? ink() : muted());
    if (change && _options.value) {                     // Which way it goes, between the number and the edge
        const float by = measures::rounded(*change, 0.1f);
        p.icon(by > 0 ? icons::chevron_up : by < 0 ? icons::chevron_down : icons::minus, cx, low + face.cap + t.px(20), t.icon(Size::Small), color_of(zone ? zone->tone : Tone::Neutral), 1.3f);
    }
}

Ref<Barometer> barometer(lv_obj_t *parent, BarometerOptions options)
{
    return make<Barometer>(parent, std::move(options));
}

// --- Altimeter ----------------------------------------------------------------------------------------------------

Altimeter::Altimeter(lv_obj_t *parent, AltimeterOptions options) : Sensed(parent, "altimeter", options.id, options.label, options.age, options.width), _options(std::move(options))
{
    _middle = true;
    _options.reference = LV_CLAMP(870.0f, _options.reference, 1085.0f);
    if (_options.on_reference) {
        put_below([this]() -> Ref<Component> {
            StepperOptions reference;
            reference.label = word("reference");
            reference.id = id() + "-reference";
            reference.value = _options.reference;
            reference.min = 870, reference.max = 1085;      // The kit's own ends: wide enough for any weather
            reference.units = {measures::unit_at(Quantity::Pressure, static_cast<int>(_options.reference_unit))};
            reference.on_change = [this](float value, const std::string &) {
                _options.reference = value;
                invalidate();
                call(_options.on_reference, value);
            };
            return stepper(obj(), std::move(reference));
        });
    }
}

void Altimeter::set(Maybe pressure)
{
    _options.pressure = pressure;
    resize();
}

void Altimeter::set_reference(float reference)
{
    _options.reference = LV_CLAMP(870.0f, reference, 1085.0f);
    if (Component *stepper = below_it()) {
        static_cast<Stepper *>(stepper)->set_value(_options.reference);
    }
    resize();
}

Maybe Altimeter::altitude() const
{
    return _options.pressure ? air::altitude(*_options.pressure, _options.reference) : std::nullopt;
}

std::string Altimeter::number() const
{
    const Maybe high = altitude();
    return high ? number_text(measures::rounded(measures::shown(*high, measures::unit_at(Quantity::Length, static_cast<int>(_options.unit))), _options.step), _options.step) : std::string();
}

std::string Altimeter::says() const
{
    const std::string high = number();
    return high.empty() ? high : joined({high + unit_after(measures::unit_at(Quantity::Length, static_cast<int>(_options.unit)).label), word("reference_is", {{"value", written(_options.reference, measures::unit_at(Quantity::Pressure, static_cast<int>(_options.reference_unit)), 0)}})});
}

Extent Altimeter::body(int width)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap;
    return {width == NATURAL ? t.metrics.column() : width, (label().empty() ? 0 : small + gap) + (tiny ? small : t.fonts.display.cap) + 2 + (_options.on_reference ? 0 : small + gap)};
}

void Altimeter::paint_body(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int gap = tiny ? 3 : t.px(14), small = t.fonts.small.cap, high = tiny ? small : t.fonts.display.cap;
    int top = 1;
    if (!label().empty()) {
        p.text(t.fonts.small, head_text(), {0, top, box.w, small}, Align::Center, muted());
        top += small + gap;
    }
    const std::string text = number();
    paint_number(p, {0, top, box.w, high}, text.empty() ? "--" : text, text.empty() ? std::string() : measures::unit_at(Quantity::Length, static_cast<int>(_options.unit)).label, text.empty() ? muted() : ink());
    if (!_options.on_reference) {
        p.text(t.fonts.small, word("reference_is", {{"value", written(_options.reference, measures::unit_at(Quantity::Pressure, static_cast<int>(_options.reference_unit)), 0)}}), {0, top + high + gap, box.w, small}, Align::Center, muted());
    }
}

Ref<Altimeter> altimeter(lv_obj_t *parent, AltimeterOptions options)
{
    return make_with<Altimeter>(parent, std::move(options));
}

// --- Air quality --------------------------------------------------------------------------------------------------

std::vector<Zone> air_zones(AirKind kind)
{
    switch (kind) {
    case AirKind::Voc:
        return {{0, 101, "as_usual", Tone::Success}, {101, 501, "more_than_usual", Tone::Warning}};
    case AirKind::Particles:
        return {{0, 16, "good", Tone::Success}, {16, 76, "fair", Tone::Warning}, {76, 1000, "poor", Tone::Danger}};
    default:
        return {{0, 1000, "good", Tone::Success}, {1000, 2001, "fair", Tone::Warning}, {2001, 40000, "poor", Tone::Danger}};
    }
}

AirQuality::AirQuality(lv_obj_t *parent, AirQualityOptions options) : Measured(parent, "air-quality", options.id, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.value)
{
    if (_options.zones.empty()) {
        _options.zones = air_zones(_options.kind);
    }
    if (!(_options.max > _options.min)) {
        static constexpr float ENDS[][2] = {{400, 2600}, {0, 500}, {0, 100}};
        _options.min = ENDS[static_cast<size_t>(_options.kind)][0], _options.max = ENDS[static_cast<size_t>(_options.kind)][1];
    }
    tell("-calibrate", "calibrate", false, _options.on_calibrate);
}

void AirQuality::set(Maybe value)
{
    _options.value = value;
    _at.go(value, theme().normal());
    resize();
}

float AirQuality::share(float value) const
{
    return series::share_of(value, _options.min, _options.max);
}

std::string AirQuality::title() const
{
    static constexpr const char *NAMES[] = {"co2", "voc_index", "particles"};
    return label().empty() ? word(NAMES[static_cast<size_t>(_options.kind)]) : label();
}

std::string AirQuality::value_text() const
{
    static constexpr const char *UNITS[] = {"ppm", "", "\xC2\xB5g/m\xC2\xB3"};
    return _options.value ? number_text(*_options.value, 1, UNITS[static_cast<size_t>(_options.kind)]) : std::string();
}

std::string AirQuality::says() const
{
    const std::string value = _options.value ? joined({value_text(), note()}) : word("not_known");
    return label().empty() ? word("label_and_value", {{"label", title()}, {"value", value}}) : _options.value ? value : std::string();
}

void AirQuality::paint_picture(Painter &p, Box box)
{
    paint_zones(p, box, _options.zones, [this](float value) { return share(value); }, _at.known(), share(_at.now()), zone() ? zone()->tone : Tone::Primary);
}

Ref<AirQuality> air_quality(lv_obj_t *parent, AirQualityOptions options)
{
    return make_with<AirQuality>(parent, std::move(options));
}

// --- Light --------------------------------------------------------------------------------------------------------

std::vector<Zone> light_zones(LightKind kind)
{
    if (kind == LightKind::Uv) {
        return {{0, 3, "uv_low", Tone::Success}, {3, 6, "uv_moderate", Tone::Warning}, {6, 8, "uv_high", Tone::Warning}, {8, 11, "uv_very_high", Tone::Danger}, {11, 20, "uv_extreme", Tone::Danger}};
    }
    return {{0, 11, "pitch_black", Tone::Neutral}, {11, 51, "very_dark", Tone::Neutral}, {51, 201, "dark_indoors", Tone::Neutral}, {201, 401, "dim_indoors", Tone::Primary}, {401, 1001, "normal_indoors", Tone::Primary}, {1001, 5001, "bright_indoors", Tone::Primary},
            {5001, 10001, "dim_outdoors", Tone::Warning}, {10001, 30001, "cloudy_outdoors", Tone::Warning}, {30001, 100001, "direct_sunlight", Tone::Warning}};
}

LightLevel::LightLevel(lv_obj_t *parent, LightLevelOptions options) : Measured(parent, "light-level", {}, options.label, options.age, options.width), _options(std::move(options)), _at(*this, _options.value ? Maybe(share(*_options.value)) : std::nullopt)
{
    if (_options.zones.empty()) {
        _options.zones = light_zones(_options.kind);
    }
}

// Lux from 1 to 100000 by its logarithm, the index from 0 to 12
float LightLevel::share(float value) const
{
    return _options.kind == LightKind::Uv ? series::share_of(value, 0, 12) : value <= 1 ? 0 : series::share_of(log10f(value), 0, 5);
}

void LightLevel::set(Maybe value)
{
    _options.value = value;
    _at.go(value ? Maybe(share(*value)) : std::nullopt, theme().normal());
    resize();
}

std::string LightLevel::title() const
{
    return label().empty() ? word(_options.kind == LightKind::Uv ? "uv_index" : "light") : label();
}

std::string LightLevel::value_text() const
{
    return _options.value ? number_text(measures::rounded(*_options.value, 1), 1, _options.kind == LightKind::Uv ? "" : "lx") : std::string();
}

std::string LightLevel::says() const
{
    const std::string value = _options.value ? joined({value_text(), note()}) : word("not_known");
    return label().empty() ? word("label_and_value", {{"label", title()}, {"value", value}}) : _options.value ? value : std::string();
}

void LightLevel::paint_picture(Painter &p, Box box)
{
    paint_zones(p, box, _options.zones, [this](float value) { return share(value); }, _at.known(), _at.now(), zone() ? zone()->tone : Tone::Primary);
}

Ref<LightLevel> light_level(lv_obj_t *parent, LightLevelOptions options)
{
    return make<LightLevel>(parent, std::move(options));
}

// --- Wind ---------------------------------------------------------------------------------------------------------

std::vector<Zone> beaufort()
{
    static constexpr float LIMITS[] = {0, 0.3f, 1.6f, 3.4f, 5.5f, 8, 10.8f, 13.9f, 17.2f, 20.8f, 24.5f, 28.5f, 32.7f, 100};
    static constexpr const char *WORDS[] = {"calm", "light_air", "light_breeze", "gentle_breeze", "moderate_breeze", "fresh_breeze", "strong_breeze", "near_gale", "gale", "strong_gale", "storm", "violent_storm", "hurricane"};
    std::vector<Zone> all;
    for (size_t i = 0; i < 13; i++) {
        all.push_back({LIMITS[i], LIMITS[i + 1], WORDS[i], i < 6 ? Tone::Success : i < 8 ? Tone::Warning : Tone::Danger});
    }
    return all;
}

Wind::Wind(lv_obj_t *parent, WindOptions options) : Faced(parent, "wind", {}, options.label, options.age, options.width, options.size), _options(std::move(options)), _from(*this, _options.from)
{
}

void Wind::set(Maybe speed, Maybe from, Maybe gust)
{
    _options.speed = speed, _options.from = from, _options.gust = gust;
    _from.turn(from, theme().normal());
    resize();
}

std::string Wind::text(float speed) const
{
    return written(speed, measures::unit_at(Quantity::Speed, static_cast<int>(_options.unit)), 0);
}

std::string Wind::number(float speed) const
{
    const Unit &unit = measures::unit_at(Quantity::Speed, static_cast<int>(_options.unit));
    return number_text(measures::rounded(measures::shown(speed, unit), unit.step), unit.step);
}

std::string Wind::about() const
{
    const Zone *zone = _options.speed ? zone_at(_options.zones, measures::rounded(*_options.speed, 0.1f)) : nullptr;
    return joined({zone ? zone_words(*zone) : std::string(), _options.from ? word("from_the", {{"point", point_name(motion::point_of(*_options.from, _options.points))}}) : std::string(), _options.gust ? word("gusts", {{"value", text(*_options.gust)}}) : std::string()});
}

std::string Wind::says() const
{
    return _options.speed ? joined({text(*_options.speed), about()}) : _options.from ? joined({word("not_known"), about()}) : std::string();
}

std::string Wind::caption() const
{
    if (!_options.speed) {
        return sentence(word("not_known"));
    }
    return (theme().metrics.tiny ? text(*_options.speed) + "\n" : std::string()) + sentence(about());      // There it has no room in the middle
}

void Wind::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int radius = box.w / 2 - 1, cx = box.cx(), cy = box.cy();
    const uint32_t edge = bit ? 0xFFFFFF : readable(colors.outline, behind(), 2);
    const Face &letters = tiny || box.w < t.px(180) ? t.fonts.small : t.fonts.text;
    const int ring = radius - (tiny ? 4 : letters.cap / 2);
    // The letters stand in the ring, which has a gap for each
    const float gap = asinf(LV_MIN(0.9f, static_cast<float>(tiny ? 6 : letters.cap) / static_cast<float>(ring))) * 57.2957795f + (tiny ? 2 : 4);
    for (int i = 0; i < 4; i++) {
        const float at = static_cast<float>(i) * 90;
        p.arc(cx, cy, ring, tiny ? 1 : t.px(3), at + gap, at + 90 - gap, edge, false);
        const int room = letters.cap * 3;
        p.text(letters, point_letters(i * 4), {circle_x(cx, static_cast<float>(ring), at) - room / 2 + 1, circle_y(cy, static_cast<float>(ring), at) - letters.cap / 2, room, letters.cap}, Align::Center, muted());
    }
    const Zone *zone = _options.speed ? zone_at(_options.zones, measures::rounded(*_options.speed, 0.1f)) : nullptr;
    if (_from.known()) {                                // An arrow in the ring, from where it comes and to the middle
        const uint32_t color = color_of(zone && zone->tone != Tone::Success ? zone->tone : Tone::Primary);
        const float a = _from.now(), out = static_cast<float>(ring + (tiny ? 2 : t.px(10))), in = static_cast<float>(ring) * 0.62f, half = tiny ? 3 : static_cast<float>(t.px(15));
        const int px = circle_x(cx, out, a), py = circle_y(cy, out, a);
        p.disc((px + circle_x(cx, in, a)) / 2, (py + circle_y(cy, in, a)) / 2, static_cast<int>((out - in) / 2) + (tiny ? 1 : t.px(8)), behind());
        const int steps = LV_MAX(2, static_cast<int>(2 * half));
        for (int i = 0; i <= steps; i++) {
            const float beside = -half + 2 * half * static_cast<float>(i) / static_cast<float>(steps), base = out - fabsf(half - fabsf(beside)) * 0.4f, turn = atan2f(beside, base) * 57.2957795f;
            p.line(circle_x(cx, in, a), circle_y(cy, in, a), circle_x(cx, hypotf(beside, base), a + turn), circle_y(cy, hypotf(beside, base), a + turn), tiny ? 1 : 2, color, false);
        }
    }
    if (tiny) {
        return;
    }
    const int room = static_cast<int>(static_cast<float>(ring) * (tiny ? 1.5f : 1.1f)), high = tiny ? t.fonts.small.cap : t.fonts.display.cap, unit = tiny ? 0 : t.fonts.small.cap + t.px(12);
    const Unit &shown = measures::unit_at(Quantity::Speed, static_cast<int>(_options.unit));
    paint_number(p, {cx - room / 2, cy - (high + unit) / 2, room, high}, _options.speed ? number(*_options.speed) : "--", {}, _options.speed ? ink() : muted());
    if (unit && _options.speed) {
        p.text(t.fonts.small, shown.label, {cx - room / 2, cy + (high + unit) / 2 - t.fonts.small.cap, room, t.fonts.small.cap}, Align::Center, muted());
    }
}

Ref<Wind> wind(lv_obj_t *parent, WindOptions options)
{
    return make<Wind>(parent, std::move(options));
}

} // namespace arx
