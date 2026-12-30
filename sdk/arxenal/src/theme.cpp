#include "../numbers.hpp"
#include "../theme.hpp"

#include <cmath>

namespace arx {

Skin graphite()
{
    Skin s = {};
    s.name = "Graphite";
    s.colors = {{0x000000, 0xFFFFFF}, {0x17181E, 0xFFFFFF}, {0x2A2D38, 0xFFFFFF}, {0x3D9BFF, 0x001428}, {0x4CC38A, 0x04170D},
                {0xF0B429, 0x211700}, {0xFF6F73, 0x2A0405}, 0x9DA1AE, 0x3B3F4C, 0xA9D3FF};
    s.surface = Surface::Flat;
    s.track = Track::Solid;
    s.thumb = Thumb::Round;
    s.states = {FocusMark::Ring, true, 14, 40};
    s.control_round = 100;
    s.card_radius = 28;
    s.stroke = 2;
    s.track_width = 12;
    s.density = 100;
    s.motion = {120, 180, 220, false};
    return s;
}

Skin paper()
{
    Skin s = {};
    s.name = "Paper";
    s.colors = {{0xEFEBDE, 0x24211C}, {0xFFFDF8, 0x24211C}, {0xDED7C6, 0x24211C}, {0x1F5D50, 0xFFFFFF}, {0x2B7548, 0xFFFFFF},
                {0x8F5300, 0xFFFFFF}, {0xB0362B, 0xFFFFFF}, 0x5A5548, 0xC6BEAD, 0xC8552D};
    s.surface = Surface::Paper;
    s.track = Track::Solid;
    s.thumb = Thumb::Ring;
    s.states = {FocusMark::Ring, true, 10, 45};
    s.control_round = 36;
    s.card_radius = 18;
    s.stroke = 2;
    s.track_width = 8;
    s.density = 96;
    s.motion = {140, 220, 260, false};
    return s;
}

Skin hairline()
{
    Skin s = {};
    s.name = "Hairline";
    s.colors = {{0x101010, 0xF7F7F7}, {0x101010, 0xF7F7F7}, {0x282828, 0xF7F7F7}, {0xF7F7F7, 0x101010}, {0x5BD18B, 0x04170D},
                {0xE9B949, 0x211700}, {0xF87171, 0x2A0405}, 0xA5A5A5, 0x4A4A4A, 0xFFFFFF};
    s.surface = Surface::Hairline;
    s.track = Track::Thin;
    s.thumb = Thumb::Bar;
    s.states = {FocusMark::Corners, false, 16, 40};
    s.control_round = 14;
    s.card_radius = 6;
    s.stroke = 2;
    s.track_width = 4;
    s.density = 90;
    s.motion = {80, 110, 140, false};
    return s;
}

Skin bubble()
{
    Skin s = {};
    s.name = "Bubble";
    s.colors = {{0x25164F, 0xFFFFFF}, {0x3A2776, 0xFFFFFF}, {0x55409F, 0xFFFFFF}, {0xFFC93C, 0x3A2500}, {0x62E3A5, 0x06291A},
                {0xFFA552, 0x341800}, {0xFF8494, 0x3A0009}, 0xCFC4F5, 0x6E5ABF, 0x86F3FF};
    s.surface = Surface::Chunky;
    s.track = Track::Solid;
    s.thumb = Thumb::Round;
    s.states = {FocusMark::Ring, true, 8, 40};
    s.control_round = 100;
    s.card_radius = 40;
    s.stroke = 4;
    s.track_width = 22;
    s.density = 106;
    s.motion = {160, 320, 340, true};
    return s;
}

Skin ink()
{
    Skin s = {};
    s.name = "Ink";
    s.colors = {{0x000000, 0xFFFFFF}, {0x000000, 0xFFFFFF}, {0x000000, 0xFFFFFF}, {0xFFFFFF, 0x000000}, {0xFFFFFF, 0x000000},
                {0xFFFFFF, 0x000000}, {0xFFFFFF, 0x000000}, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF};
    s.surface = Surface::Ink;
    s.track = Track::Hatched;
    s.thumb = Thumb::Square;
    s.states = {FocusMark::Corners, false, 100, 0};
    s.control_round = 0;
    s.card_radius = 0;
    s.stroke = 3;
    s.track_width = 16;
    s.density = 96;
    s.motion = {0, 0, 0, false};
    return s;
}

Skin console()
{
    Skin s = {};
    s.name = "Console";
    s.colors = {{0x080500, 0xFFC860}, {0x140E02, 0xFFC860}, {0x2B1F06, 0xFFC860}, {0xFFB000, 0x1A1000}, {0xA6E05A, 0x101C02},
                {0xFFE08A, 0x1F1600}, {0xFF7A55, 0x2B0A00}, 0xC9933A, 0x6B4E12, 0xFFF0C4};
    s.surface = Surface::Glow;
    s.track = Track::Segments;
    s.thumb = Thumb::Bar;
    s.states = {FocusMark::Glow, true, 18, 38};
    s.control_round = 10;
    s.card_radius = 4;
    s.stroke = 2;
    s.track_width = 16;
    s.density = 94;
    s.capitals = true;
    s.motion = {60, 120, 120, false};
    return s;
}

Skin Skins::at(int index)
{
    switch (index) {
    case 1: return paper();
    case 2: return hairline();
    case 3: return bubble();
    case 4: return ink();
    case 5: return console();
    default: return graphite();
    }
}

const char *Skins::id(int index)
{
    static const char *const ids[] = {"graphite", "paper", "hairline", "bubble", "ink", "console"};
    static_assert(sizeof(ids) / sizeof(ids[0]) == COUNT);
    return ids[index >= 0 && index < COUNT ? index : 0];
}

Metrics Metrics::of(int width, int height, bool round)
{
    Metrics m = {};
    m.width = static_cast<int16_t>(width);
    m.height = static_cast<int16_t>(height);
    m.round = round;
    m.animate = true;
    const int side = LV_MIN(width, height);
    m.scale = side / 466.0f;
    m.tiny = side < TINY_BELOW;
    if (m.tiny) {
        m.input = Input::DialOnly;
        const int row = LV_CLAMP(tiny::ROW_LEAST, side * tiny::ROW_SHARE / 100, tiny::ROW_MOST);
        for (int i = 0; i < 3; i++) {
            m.control[i] = static_cast<int16_t>(row + tiny::CONTROL[i]);
            m.icon[i] = static_cast<int16_t>(tiny::ICON[i]);
        }
        m.gap = tiny::GAP;
        m.pad = tiny::PAD;
        m.thumb = tiny::THUMB;
        return m;
    }
    const float sizes[] = {48, 64, 84}, icons[] = {26, 34, 46};
    for (int i = 0; i < 3; i++) {
        m.control[i] = static_cast<int16_t>(m.px(sizes[i]));
        m.icon[i] = static_cast<int16_t>(m.px(icons[i]));
    }
    m.gap = static_cast<int16_t>(m.px(12));
    m.pad = static_cast<int16_t>(m.px(22));
    m.thumb = static_cast<int16_t>(m.px(36));
    return m;
}

Metrics Metrics::without_dial() const
{
    Metrics m = *this;
    m.no_dial = true, m.dial_turns_only = false;
    m.input = Input::TouchAndDial;
    return m;
}

Metrics Metrics::part(int width, int height) const
{
    Metrics m = *this;
    m.width = static_cast<int16_t>(width), m.height = static_cast<int16_t>(height);
    m.round = false;
    m.inset_top = m.inset_bottom = 0;
    return m;
}

int Metrics::px(float at_466) const
{
    return at_466 <= 0 ? 0 : LV_MAX(1, to_whole(at_466 * scale));
}

int Metrics::free_width(int top, int bottom) const
{
    if (!round) {
        return width;
    }
    const float r = LV_MIN(width, height) / 2.0f;
    const float far = LV_MAX(fabsf(top - height / 2.0f), fabsf(bottom - height / 2.0f));
    return far >= r ? 0 : static_cast<int>(2 * sqrtf(r * r - far * far));
}

int Metrics::column() const
{
    return round ? static_cast<int>(LV_MIN(width, height) * ROUND_COLUMN) : width - 2 * (tiny ? tiny::BESIDE_COLUMN : pad);
}

Face::Face(const lv_font_t *from) : font(from)
{
    if (!font) {
        return;
    }
    ascent = static_cast<int16_t>(lv_font_get_line_height(font) - font->base_line);
    lv_font_glyph_dsc_t glyph = {};
    cap = lv_font_get_glyph_dsc(font, &glyph, 'H', 0) && glyph.box_h ? static_cast<int16_t>(glyph.box_h + glyph.ofs_y)
                                                                      : static_cast<int16_t>(ascent * 7 / 10);
    // Fonts disagree about the height of a line, so it follows the letters instead
    line = static_cast<int16_t>(cap < 9 ? cap + 4 : cap * 19 / 10);
}

Fonts::Fonts(const lv_font_t *s, const lv_font_t *t, const lv_font_t *h, const lv_font_t *d)
    : small(s), text(t), title(h), display(d ? d : h)
{
}

Role Theme::tone(Tone tone) const
{
    switch (tone) {
    case Tone::Primary: return skin.colors.primary;
    case Tone::Success: return skin.colors.success;
    case Tone::Warning: return skin.colors.warning;
    case Tone::Danger: return skin.colors.danger;
    default: return skin.colors.raised;
    }
}

uint32_t mix(uint32_t a, uint32_t b, int percent)
{
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const int from = (a >> shift) & 0xFF, to = (b >> shift) & 0xFF;
        out |= static_cast<uint32_t>(from + (to - from) * percent / 100) << shift;
    }
    return out;
}

static float luminance(uint32_t color)
{
    const auto linear = [](uint32_t part) {
        const float x = (part & 0xFF) / 255.0f;
        return x * (x * (x * 0.305306011f + 0.682171111f) + 0.012522878f);     // Close to sRGB's curve
    };
    return 0.2126f * linear(color >> 16) + 0.7152f * linear(color >> 8) + 0.0722f * linear(color);
}

float contrast(uint32_t a, uint32_t b)
{
    const float x = luminance(a) + 0.05f, y = luminance(b) + 0.05f;
    return x > y ? x / y : y / x;
}

uint32_t readable(uint32_t color, uint32_t behind, float at_least)
{
    const uint32_t end = contrast(0xFFFFFF, behind) >= contrast(0x000000, behind) ? 0xFFFFFF : 0x000000;
    for (int percent = 0; percent < 100; percent += 10) {
        const uint32_t now = mix(color, end, percent);
        if (contrast(now, behind) >= at_least) {
            return now;
        }
    }
    return end;
}

const char *hard_to_read(const Skin &skin)
{
    const Colors &c = skin.colors;
    const struct {
        const char *name;
        uint32_t a, b;
        float at_least;
    } pairs[] = {
        {"background", c.background.on, c.background.color, 4.5f}, {"surface", c.surface.on, c.surface.color, 4.5f},
        {"background's text on surface", c.background.on, c.surface.color, 4.5f},
        {"background's text on raised", c.background.on, c.raised.color, 4.5f},
        {"raised", c.raised.on, c.raised.color, 4.5f},             {"primary", c.primary.on, c.primary.color, 4.5f},
        {"success", c.success.on, c.success.color, 4.5f},          {"warning", c.warning.on, c.warning.color, 4.5f},
        {"danger", c.danger.on, c.danger.color, 4.5f},             {"muted on background", c.muted, c.background.color, 4.5f},
        {"muted on surface", c.muted, c.surface.color, 4.5f},      {"focus", c.focus, c.background.color, 3},
    };
    for (const auto &pair : pairs) {
        if (contrast(pair.a, pair.b) < pair.at_least) {
            return pair.name;
        }
    }
    return nullptr;
}

} // namespace arx
