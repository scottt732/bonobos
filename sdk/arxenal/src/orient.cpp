#include "../orient.hpp"
#include "../sizes.hpp"

#include <cmath>

namespace arx {

static constexpr float DEGREES = 57.2957795f;
static const char *const DEGREE = "\xC2\xB0";

// --- Level --------------------------------------------------------------------------------------------------------

Level::Level(lv_obj_t *parent, LevelOptions options) : Faced(parent, "level", options.id, options.label, options.age, options.width, options.size), _options(std::move(options)), _x(*this, _options.x), _y(*this, _options.y)
{
    tell("-zero", "set_zero", true, _options.on_zero);
}

void Level::set(Maybe x, Maybe y)
{
    _options.x = x;
    _options.y = y;
    _x.go(x, theme().quick());
    _y.go(y, theme().quick());
    resize();
}

bool Level::is_level() const
{
    return known() && std::hypot(at(_options.x), _options.two_axes ? at(_options.y) : 0) <= _options.within + _options.step / 100;
}

Extent Level::face(int width) const
{
    if (_options.two_axes) {
        return Faced::face(width);
    }
    const Theme &t = theme();
    const int wide = LV_MIN(_options.size ? _options.size : sizes::VIAL_WIDTH.of(t), width == NATURAL ? 10000 : width);
    return {wide, LV_MIN(sizes::VIAL_HEIGHT.of(t), wide / 2)};
}

std::vector<std::string> Level::sides() const
{
    if (!known()) {
        return {};
    }
    if (is_level()) {
        return {word("is_level")};
    }
    const auto side = [&](const Maybe &value, const char *more, const char *less) {
        const float here = at(value);
        return here == 0 ? std::string() : word(here > 0 ? more : less, {{"angle", number_text(fabsf(here), _options.step, DEGREE)}});
    };
    return {side(_options.x, "higher_right", "higher_left"), _options.two_axes ? side(_options.y, "higher_top", "higher_bottom") : std::string()};
}

std::string Level::says() const
{
    return joined(sides());
}

std::string Level::caption() const
{
    std::string all;
    for (const std::string &one : sides()) {
        all += (all.empty() || one.empty() ? "" : "\n") + sentence(one);
    }
    return all.empty() ? sentence(word("not_known")) : all;
}

void Level::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int line = tiny ? 1 : t.px(3), high = _options.two_axes ? box.w : box.h, cx = box.cx(), cy = box.cy();
    const uint32_t strong = is_level() ? color_of(Tone::Success) : bit ? 0xFFFFFF : readable(colors.primary.color, behind(), 3), edge = bit ? 0xFFFFFF : readable(colors.outline, behind(), 2), fill = level_fill(t, is_level() ? Tone::Success : Tone::Primary, behind());
    const int bubble = _options.two_axes ? LV_MAX(3, high * 11 / 100) : high / 2 - 2 * line, mark = bubble + 2 * line;
    const float range = _options.range > 0 ? _options.range : 10;
    if (_options.two_axes) {
        const int radius = box.w / 2 - 1;
        p.disc(cx, cy, radius, fill);
        p.circle(cx, cy, radius, line, edge);
        p.line(cx - radius + line, cy, cx - mark, cy, 1, edge), p.line(cx + mark, cy, cx + radius - line, cy, 1, edge);
        p.line(cx, cy - radius + line, cx, cy - mark, 1, edge), p.line(cx, cy + mark, cx, cy + radius - line, 1, edge);
        if (!tiny) {
            p.circle(cx, cy, (radius + mark) / 2, 1, edge);
        }
        p.circle(cx, cy, mark, line, known() ? strong : edge);
        if (known()) {                                  // It stops at the edge, in the direction where it is
            const float dx = _x.now() / range, dy = _y.now() / range, far = LV_MAX(1.0f, hypotf(dx, dy)), way = static_cast<float>(radius - bubble - 2 * line);
            p.disc(cx + to_whole(dx / far * way), cy - to_whole(dy / far * way), bubble, strong);
        }
        return;
    }
    const int radius = t.skin.control_round >= 30 ? box.h / 2 : t.control_radius(box.h);
    p.rect(box, radius, fill);
    p.frame(box, radius, edge, line);
    if (known()) {
        const float share = LV_CLAMP(-1.0f, _x.now() / range, 1.0f);
        p.disc(cx + to_whole(share * static_cast<float>(box.w / 2 - box.h / 2)), cy, bubble, strong);
    }
    for (const int side : {-1, 1}) {
        p.rect({cx + side * mark - line / 2, box.y + line, line, box.h - 2 * line}, 0, known() ? strong : edge);
    }
}

Ref<Level> level(lv_obj_t *parent, LevelOptions options)
{
    return make_with<Level>(parent, std::move(options));
}

// --- Attitude -----------------------------------------------------------------------------------------------------

Attitude::Attitude(lv_obj_t *parent, AttitudeOptions options) : Faced(parent, "attitude", {}, options.label, options.age, options.width, options.size), _options(std::move(options)), _pitch(*this, _options.pitch), _roll(*this, _options.roll)
{
}

void Attitude::set(Maybe pitch, Maybe roll)
{
    _options.pitch = pitch;
    _options.roll = roll;
    _pitch.go(pitch, theme().quick());
    _roll.turn(roll, theme().quick());
    resize();
}

std::vector<std::string> Attitude::sides() const
{
    if (!known()) {
        return {};
    }
    const float pitch = measures::rounded(*_options.pitch, _options.step), roll = measures::rounded(motion::turn(0, *_options.roll), _options.step);
    const auto part = [&](float value, const char *more, const char *less) { return value == 0 ? std::string() : word(value > 0 ? more : less, {{"angle", number_text(fabsf(value), _options.step, DEGREE)}}); };
    const std::vector<std::string> both = {part(pitch, "nose_up", "nose_down"), part(roll, "rolled_right", "rolled_left")};
    return both[0].empty() && both[1].empty() ? std::vector<std::string>{word("is_level")} : both;
}

std::string Attitude::says() const
{
    return joined(sides());
}

std::string Attitude::caption() const
{
    if (!theme().metrics.tiny || !known()) {
        return sentence(known() ? says() : word("not_known"));
    }
    std::string all;
    for (const std::string &one : sides()) {
        all += (all.empty() || one.empty() ? "" : "\n") + sentence(one);
    }
    return all;
}

void Attitude::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int radius = box.w / 2 - 1, cx = box.cx(), cy = box.cy(), line = tiny ? 1 : t.px(3);
    const uint32_t edge = bit ? 0xFFFFFF : readable(colors.outline, behind(), 2);
    if (!known()) {
        p.circle(cx, cy, radius, line, edge);
        p.line(cx - radius / 2, cy, cx + radius / 2, cy, line, edge);
        return;
    }
    const auto [sky, ground, on_sky, on_ground, wings] = horizon_colors(t, behind());
    const motion::Horizon horizon(_pitch.now(), _roll.now());
    const float share = 1 / static_cast<float>(radius), change = horizon.below(share, 0) - horizon.below(0, 0);        // From one pixel to the next at its right
    for (int y = -radius; y <= radius; y++) {
        const int half = static_cast<int>(sqrtf(static_cast<float>(radius * radius - y * y)));
        const float middle = horizon.below(0, static_cast<float>(y) * share);
        const bool ground_first = horizon.below(static_cast<float>(-half) * share, static_cast<float>(y) * share) > 0;
        // Where the edge crosses this row: what is at its left goes up to there
        const int cut = fabsf(change) < 1e-7f ? half + 1 : static_cast<int>(LV_CLAMP(static_cast<float>(-half), ceilf(-middle / change), static_cast<float>(half + 1)));
        if (cut > -half) {
            p.rect({cx - half, cy + y, cut + half, 1}, 0, ground_first ? ground : sky);
        }
        if (cut <= half) {
            p.rect({cx + cut, cy + y, half + 1 - cut, 1}, 0, change > 0 ? ground : sky);
        }
    }
    // A line for every ten degrees, as long as it stays on the face. Only few on a tiny one
    for (int degree = -90; degree <= 90; degree += tiny ? 20 : 10) {
        const float wide = degree % 20 == 0 ? 0.3f : 0.18f;
        const auto left = horizon.on_line(static_cast<float>(degree), -wide), right = horizon.on_line(static_cast<float>(degree), wide);
        if (degree == 0 || hypotf(left.x + right.x, left.y + right.y) / 2 > 0.72f || (tiny && bit)) {
            continue;
        }
        const auto pixel = [&](float place) { return to_whole(place * static_cast<float>(radius)); };
        p.line(cx + pixel(left.x), cy + pixel(left.y), cx + pixel(right.x), cy + pixel(right.y), tiny ? 1 : t.px(2), degree > 0 ? on_sky : on_ground);
    }
    p.circle(cx, cy, radius, line, edge);
    // What it is on: two wings and a point, which stay
    const int wing = radius * 34 / 100, from = radius * 16 / 100, thick = tiny ? 1 : t.px(7);
    if (bit) {                                          // They have to be seen on both
        p.rect({cx - from - wing - 2, cy - thick / 2 - 2, 2 * (from + wing) + 4, thick + 4}, 0, 0);
    }
    p.line(cx - from - wing, cy, cx - from, cy, thick, wings), p.line(cx + from, cy, cx + from + wing, cy, thick, wings);
    p.disc(cx, cy, tiny ? 1 : t.px(5), wings);
    // How far it is rolled, along the edge
    if (!tiny) {
        const float up = -_roll.now(), far = static_cast<float>(radius - line);
        p.line(circle_x(cx, far, up), circle_y(cy, far, up), circle_x(cx, far - static_cast<float>(t.px(16)), up), circle_y(cy, far - static_cast<float>(t.px(16)), up), t.px(5), on_sky, false);
        p.line(cx, cy - radius + line, cx, cy - radius + line + t.px(10), t.px(5), wings, false);
    }
}

Ref<Attitude> attitude(lv_obj_t *parent, AttitudeOptions options)
{
    return make<Attitude>(parent, std::move(options));
}

// --- Compass ------------------------------------------------------------------------------------------------------

static const char *const POINTS[] = {"north", "north_northeast", "northeast", "east_northeast", "east", "east_southeast", "southeast", "south_southeast", "south", "south_southwest", "southwest", "west_southwest", "west", "west_northwest", "northwest", "north_northwest"};

std::string point_name(int point)
{
    return word(POINTS[static_cast<size_t>(point & 15)]);
}

std::string point_letters(int point)
{
    return word(std::string(POINTS[static_cast<size_t>(point & 15)]) + "_short");
}

Compass::Compass(lv_obj_t *parent, CompassOptions options) : Faced(parent, "compass", options.id, options.label, options.age, options.width, options.size), _options(std::move(options)), _at(*this, _options.heading), _to(*this, _options.target)
{
    tell("-calibrate", "calibrate", false, _options.on_calibrate);
}

void Compass::set(Maybe heading)
{
    _options.heading = heading;
    _at.turn(heading, theme().normal());
    resize();
}

void Compass::set_target(Maybe degrees)
{
    _options.target = degrees;
    _to.turn(degrees, theme().normal());
    resize();
}

std::string Compass::turn_words() const
{
    const int turn = static_cast<int>(motion::turn(static_cast<float>(degrees()), measures::rounded(*_options.target, 1)));
    return turn == 0 ? word("straight_on") : word(turn > 0 ? "to_the_right" : "to_the_left", {{"angle", number_text(static_cast<float>(LV_ABS(turn)), 1, DEGREE)}});
}

std::string Compass::says() const
{
    if (!_options.heading) {
        return {};
    }
    const std::string heading = word("heading", {{"n", std::to_string(degrees())}, {"point", point_name(point())}});
    if (!_options.target) {
        return heading;
    }
    return joined({heading, word("target_at", {{"n", std::to_string(static_cast<int>(motion::around(measures::rounded(*_options.target, 1))))}}), turn_words()});
}

std::string Compass::caption() const
{
    const std::string turn = sentence(!_options.heading ? word("not_known") : _options.target ? turn_words() : std::string());
    if (!theme().metrics.tiny || !_options.heading) {
        return turn;
    }
    // There it has no room in the middle
    return number_text(static_cast<float>(degrees()), 1, DEGREE) + " " + point_letters(point()) + (turn.empty() ? "" : "\n" + turn);
}

void Compass::paint_face(Painter &p, Box box)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit(), known = _at.known();
    const int radius = box.w / 2 - 1, cx = box.cx(), cy = box.cy();
    const uint32_t strong = bit ? 0xFFFFFF : readable(colors.primary.color, behind(), 3), edge = bit ? 0xFFFFFF : readable(colors.outline, behind(), 2), north = bit ? 0xFFFFFF : readable(colors.danger.color, behind());
    // Up is where it points, or north. Without a heading nothing says where north is
    const float zero = known && !_options.fixed ? -_at.now() : 0;
    p.circle(cx, cy, radius, tiny ? 1 : t.px(3), edge);
    const int out = radius - (tiny ? 2 : t.px(8));
    for (int degree = 0; degree < 360; degree += tiny ? 45 : 15) {
        const bool large = degree % 90 == 0;
        const float angle = static_cast<float>(degree) + zero, inner = static_cast<float>(out - (tiny ? 2 : t.px(degree % 45 ? 7 : 12)));
        if (!large) {
            p.line(circle_x(cx, static_cast<float>(out), angle), circle_y(cy, static_cast<float>(out), angle), circle_x(cx, inner, angle), circle_y(cy, inner, angle), tiny ? 1 : t.px(2), edge, false);
        }
    }
    const Face &face = tiny || box.w < t.px(180) ? t.fonts.small : t.fonts.text;
    const int far = out - (tiny ? 4 : face.cap / 2 + t.px(2)), room = tiny ? 12 : t.px(44);
    for (int i = 0; i < 16; i += 4) {
        const float angle = static_cast<float>(i) * 22.5f + zero;
        p.text(face, point_letters(i), {circle_x(cx, static_cast<float>(far), angle) - room / 2, circle_y(cy, static_cast<float>(far), angle) - face.cap / 2, room, face.cap}, Align::Center, !known ? muted() : i ? ink() : north);
    }
    const auto pointer = [&](float angle, float tip, float base, float half, uint32_t color) {       // A triangle, as lines side by side
        const int steps = LV_MAX(2, static_cast<int>(2 * half));
        for (int i = 0; i <= steps; i++) {
            const float beside = -half + 2 * half * static_cast<float>(i) / static_cast<float>(steps), turn = atan2f(beside, base) * DEGREES;
            p.line(circle_x(cx, tip, angle), circle_y(cy, tip, angle), circle_x(cx, hypotf(beside, base), angle + turn), circle_y(cy, hypotf(beside, base), angle + turn), tiny ? 1 : 2, color, false);
        }
    };
    if (_to.known() && (known || _options.fixed)) {
        const float angle = _to.now() + zero;
        const int size = tiny ? 2 : t.px(9);
        p.disc(circle_x(cx, static_cast<float>(radius - size / 2), angle), circle_y(cy, static_cast<float>(radius - size / 2), angle), size + (tiny ? 1 : t.px(3)), behind());
        p.disc(circle_x(cx, static_cast<float>(radius - size / 2), angle), circle_y(cy, static_cast<float>(radius - size / 2), angle), size, color_of(Tone::Success));
    }
    const int middle = far - face.cap / 2 - (tiny ? 2 : t.px(6));      // What the letters leave
    if (_options.fixed && known) {
        pointer(_at.now(), static_cast<float>(middle), static_cast<float>(middle) * (tiny ? -0.6f : 0.72f), static_cast<float>(middle) * (tiny ? 0.5f : 0.15f), strong);
    } else if (known) {                                 // Where up is, inside of the letters
        pointer(0, static_cast<float>(middle), static_cast<float>(middle) * (tiny ? -0.6f : 0.8f), static_cast<float>(middle) * (tiny ? 0.5f : 0.12f), strong);
    }
    const Face &number = tiny || box.w < t.px(150) ? t.fonts.small : _options.fixed && box.w < t.px(210) ? t.fonts.text : t.fonts.title;
    const int wide = middle * (_options.fixed ? 11 : 15) / 10, gap = tiny ? 2 : t.px(12);
    if (tiny) {
        return;
    }
    const int high = number.cap + (known ? gap + t.fonts.small.cap : 0), top = cy - high / 2 + (known ? t.px(4) : 0);
    p.text(number, known ? number_text(static_cast<float>(degrees()), 1, DEGREE) : "--", {cx - wide / 2, top, wide, number.cap}, Align::Center, known ? ink() : muted());
    if (known) {
        p.text(t.fonts.small, point_letters(point()), {cx - wide / 2, top + number.cap + gap, wide, t.fonts.small.cap}, Align::Center, muted());
    }
}

Ref<Compass> compass(lv_obj_t *parent, CompassOptions options)
{
    return make_with<Compass>(parent, std::move(options));
}

// --- Axes ---------------------------------------------------------------------------------------------------------

Axes::Axes(lv_obj_t *parent, AxesOptions options) : Measured(parent, "axes", options.id, options.label, options.age, options.width), _options(std::move(options)), _x(*this, _options.x), _y(*this, _options.y), _z(*this, _options.z)
{
    tell("-zero", "set_zero", true, _options.on_zero);
}

void Axes::set(Maybe x, Maybe y, Maybe z)
{
    _options.x = x, _options.y = y, _options.z = z;
    _x.go(x, theme().quick()), _y.go(y, theme().quick()), _z.go(z, theme().quick());
    resize();
}

Maybe Axes::magnitude() const
{
    if (!_options.magnitude || !_options.x || !_options.y || !_options.z) {
        return {};
    }
    return motion::magnitude({*_options.x, *_options.y, *_options.z});
}

float Axes::range() const
{
    static constexpr float RANGES[] = {20, 250, 100};
    return _options.range > 0 ? _options.range : RANGES[static_cast<size_t>(_options.kind)];
}

std::string Axes::text(Maybe value) const
{
    return value ? written(*value, measures::unit_named(quantity(), _options.unit), _options.step) : "--";
}

std::string Axes::number(float value) const
{
    return written(value, measures::unit_named(quantity(), _options.unit), _options.step, false);
}

std::string Axes::says() const
{
    if (!_options.x && !_options.y && !_options.z) {
        return {};
    }
    const auto one = [&](const char *name, const Maybe &value) { return word("name_and_value", {{"name", name}, {"value", value ? text(value) : word("not_known")}}); };
    return joined({one("x", _options.x), one("y", _options.y), one("z", _options.z), magnitude() ? word("in_all", {{"value", text(magnitude())}}) : std::string()});
}

int Axes::picture() const
{
    return 3 * sizes::AXIS_ROW.of(theme());
}

void Axes::paint_picture(Painter &p, Box box)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const Face &small = t.fonts.small;
    const int row = box.h / 3, high = tiny ? 5 : t.px(14), letter = tiny ? 9 : t.px(26), values = LV_MIN(text_width(small, "-" + (tiny ? number(range()) : text(range()))) + 2, box.w * 4 / 10), left = box.x + letter, wide = box.w - letter - values - (tiny ? 3 : t.px(12)), zero = left + wide / 2;
    static constexpr Tone TONES[] = {Tone::Danger, Tone::Success, Tone::Primary};
    const std::pair<const Maybe *, const MaybeTween *> all[] = {{&_options.x, &_x}, {&_options.y, &_y}, {&_options.z, &_z}};
    for (int i = 0; i < 3; i++) {
        const auto &[value, way] = all[i];
        const int middle = box.y + row * i + row / 2, radius = LV_MIN(t.control_radius(high), t.px(4));
        const char name[] = {static_cast<char>('x' + i), 0};
        p.text(small, name, {box.x, middle - small.cap / 2, letter, small.cap}, Align::Left, muted());
        if (bit) {
            p.rect({left, middle, wide, 1}, 0, 0xFFFFFF);
        } else {
            p.rect({left, middle - high / 2, wide, high}, radius, t.skin.track == Track::Thin ? t.colors().outline : t.colors().raised.color);
        }
        if (value->has_value()) {
            const int to = zero + to_whole(LV_CLAMP(-1.0f, way->now() / range(), 1.0f) * static_cast<float>(wide / 2));
            p.rect({LV_MIN(zero, to), middle - high / 2, LV_MAX(tiny ? 1 : t.px(2), LV_ABS(to - zero)), high}, 0, color_of(TONES[i]));
        }
        p.rect({zero - (tiny ? 0 : 1), middle - high / 2 - (tiny ? 1 : t.px(4)), tiny ? 1 : 2, high + 2 * (tiny ? 1 : t.px(4))}, 0, muted());
        p.text(small, tiny && value->has_value() ? number(**value) : text(*value), {box.right() - values, middle - small.cap / 2, values, small.cap}, Align::Right, value->has_value() ? ink() : muted());
    }
}

Ref<Axes> axes(lv_obj_t *parent, AxesOptions options)
{
    return make_with<Axes>(parent, std::move(options));
}

} // namespace arx
