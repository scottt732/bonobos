#include "../paint.hpp"

#include <cmath>

namespace arx {

static constexpr float RADIANS = 3.14159265f / 180;

int circle_x(int cx, float radius, float degrees)
{
    return cx + to_whole(sinf(degrees * RADIANS) * radius);
}

int circle_y(int cy, float radius, float degrees)
{
    return cy - to_whole(cosf(degrees * RADIANS) * radius);
}

int edge_height(const Theme &theme)
{
    return theme.skin.surface == Surface::Chunky && !theme.metrics.tiny ? theme.px(6) : 0;
}

int focus_reach(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : theme.px(theme.skin.states.focus == FocusMark::Glow ? 18 : 10);
}

int focus_room(const Theme &theme, bool held)
{
    return theme.metrics.tiny ? 2 : theme.px(3) + theme.px(held ? 6 : 3);
}

Look control_look(const Theme &theme, Variant variant, Tone tone, uint8_t state, uint32_t behind)
{
    const Skin &skin = theme.skin;
    const Colors &colors = skin.colors;
    if ((state & DISABLED) && variant == Variant::Solid) {
        tone = Tone::Neutral;       // Something that can't be used doesn't call for attention
    }
    const bool neutral = tone == Tone::Neutral;
    const Role role = theme.tone((state & ERROR) ? Tone::Danger : tone);
    Look look;
    look.pushed = state & PRESSED;
    if (skin.one_bit()) {
        look.filled = (variant == Variant::Solid) != look.pushed;
        look.fill = look.filled ? 0xFFFFFF : 0;
        look.ink = look.line = look.filled ? 0 : 0xFFFFFF;
        look.border = variant == Variant::Ghost || look.filled ? 0 : static_cast<uint8_t>(theme.metrics.tiny ? 1 : theme.stroke());
        return look;
    }
    const uint32_t tinted = readable(neutral ? colors.background.on : role.color, behind);
    const uint8_t stroke = static_cast<uint8_t>(theme.stroke());
    switch (variant) {
    case Variant::Solid:
        look.filled = look.deep = true;
        look.fill = role.color;
        look.ink = readable(role.on, role.color);
        look.shines = !neutral;
        break;
    case Variant::Soft:
        look.filled = look.deep = skin.surface != Surface::Hairline;
        look.fill = neutral ? colors.raised.color : mix(behind, role.color, 20);
        look.ink = neutral ? readable(colors.raised.on, look.fill) : readable(role.color, look.filled ? look.fill : behind);
        if (skin.surface == Surface::Hairline || skin.surface == Surface::Glow) {
            look.border = stroke;
            look.line = neutral || !look.filled ? colors.outline : mix(behind, role.color, 50);
        }
        break;
    case Variant::Outline:
        look.border = stroke;
        look.line = neutral ? colors.outline : role.color;
        look.ink = tinted;
        break;
    case Variant::Ghost:
        look.ink = tinted;
        break;
    }
    if (look.pushed) {
        look.fill = mix(look.filled ? look.fill : behind, look.ink, skin.states.pressed_mix);
        look.filled = true;
    }
    return look;
}

Look card_look(const Theme &theme, uint32_t behind)
{
    const Colors &colors = theme.colors();
    Look look;
    look.ink = colors.surface.on;
    look.line = colors.outline;
    look.fill = colors.surface.color;
    look.filled = true;
    look.deep = true;
    switch (theme.skin.surface) {
    case Surface::Flat:
        if (look.fill == behind) {
            look.fill = colors.raised.color;        // A card on a card
        }
        break;
    case Surface::Chunky:
        break;
    default:
        look.border = static_cast<uint8_t>(theme.metrics.tiny ? 1 : theme.stroke());
        break;
    }
    return look;
}

// --- Colours that components mix ----------------------------------------------------------------------------------

static bool has_lines(const Theme &theme)
{
    return theme.skin.one_bit() || theme.skin.surface == Surface::Hairline;
}

static uint8_t thin(const Theme &theme)
{
    return static_cast<uint8_t>(theme.metrics.tiny ? 1 : theme.stroke());
}

uint32_t tone_color(const Theme &theme, Tone tone)
{
    return tone == Tone::Neutral ? theme.colors().muted : theme.tone(tone).color;
}

Look list_window_look(const Theme &theme, uint32_t behind)
{
    Look look = control_look(theme, theme.skin.one_bit() ? Variant::Solid : Variant::Soft, Tone::Primary, 0, behind);
    look.deep = false;
    if (theme.skin.surface == Surface::Hairline) {
        look.border = static_cast<uint8_t>(theme.stroke());
        look.line = theme.colors().primary.color;
    }
    return look;
}

RowColors list_colors(const Theme &theme, uint32_t behind, bool inside)
{
    const Colors &colors = theme.colors();
    const Look look = list_window_look(theme, behind);
    const uint32_t ground = inside && look.filled ? look.fill : behind;
    if (inside && theme.skin.one_bit()) {
        return {look.ink, look.ink, look.ink, look.ink, ground};
    }
    return {inside ? readable(colors.background.on, ground) : colors.background.on, readable(colors.danger.color, ground), readable(colors.muted, ground), readable(colors.primary.color, ground, 3), ground};
}

uint32_t list_icon(const Theme &theme, Tone tone, uint32_t behind, bool inside)
{
    const RowColors row = list_colors(theme, behind, inside);
    const uint32_t color = tone != Tone::Neutral ? theme.tone(tone).color : inside ? theme.colors().primary.color : theme.colors().muted;
    return theme.skin.one_bit() ? row.text : readable(color, row.ground, 3);
}

// The ink is that of its icon
Look alert_look(const Theme &theme, Tone tone, uint32_t behind)
{
    const uint32_t color = tone_color(theme, tone);
    const bool lines = has_lines(theme) || theme.skin.surface == Surface::Glow;
    Look look;
    look.filled = !lines;
    look.fill = lines ? behind : mix(behind, color, theme.skin.surface == Surface::Paper ? 14 : 20);
    look.border = lines ? thin(theme) : 0;
    look.line = theme.skin.one_bit() ? 0xFFFFFF : color;
    look.ink = readable(color, look.fill, 3);
    return look;
}

uint32_t alert_text(const Theme &theme, const Look &look)
{
    const Colors &colors = theme.colors();
    return readable(look.filled ? mix(colors.background.on, look.fill, 15) : colors.muted, look.fill);
}

Look avatar_look(const Theme &theme, Tone tone, uint32_t behind)
{
    const Colors &colors = theme.colors();
    const bool neutral = tone == Tone::Neutral, bit = theme.skin.one_bit();
    const uint32_t color = theme.tone(tone).color;
    Look look;
    look.filled = !has_lines(theme);
    look.fill = !look.filled ? behind : neutral ? colors.raised.color : mix(behind, color, 24);
    look.border = look.filled ? 0 : thin(theme);
    look.line = bit ? 0xFFFFFF : colors.outline;
    look.ink = bit ? 0xFFFFFF : readable(neutral ? colors.raised.on : color, look.fill);
    return look;
}

Look art_look(const Theme &theme, uint32_t behind)
{
    const Colors &colors = theme.colors();
    const bool bit = theme.skin.one_bit();
    Look look;
    look.filled = !has_lines(theme);
    look.fill = look.filled ? mix(behind, colors.primary.color, 24) : behind;
    look.border = look.filled ? 0 : static_cast<uint8_t>(theme.stroke());
    look.line = bit ? 0xFFFFFF : colors.outline;
    look.ink = readable(colors.primary.color, look.fill, 3);
    return look;
}

Look toast_look(const Theme &theme)
{
    const Colors &colors = theme.colors();
    Look look = card_look(theme, colors.background.color);
    if (!look.border || theme.skin.surface == Surface::Chunky) {
        look.fill = colors.raised.color;
        look.ink = colors.raised.on;
    }
    look.deep = theme.skin.surface == Surface::Paper;
    return look;
}

// The other way around than the screen, so that it stands out without a shadow
Look hint_look(const Theme &theme)
{
    Look look;
    look.filled = true;
    look.fill = theme.colors().background.on;
    look.ink = readable(theme.colors().background.color, look.fill);
    return look;
}

Look switch_look(const Theme &theme, bool on)
{
    const Colors &colors = theme.colors();
    Look look;
    look.filled = on;
    look.fill = colors.primary.color;
    look.ink = colors.primary.on;
    look.line = colors.muted;
    if (theme.skin.one_bit()) {
        look.fill = look.line = 0xFFFFFF;
        look.ink = on ? 0 : 0xFFFFFF;
    } else if (!on && (theme.skin.surface == Surface::Hairline || theme.skin.surface == Surface::Glow)) {
        look.ink = colors.muted;
    } else if (!on) {
        const bool paper = theme.skin.surface == Surface::Paper;
        look.filled = true;
        look.fill = mix(colors.raised.color, colors.muted, paper ? 45 : 18);
        look.ink = paper ? colors.surface.color : colors.background.on;
    }
    look.border = look.filled ? 0 : thin(theme);
    return look;
}

uint32_t dividing_line(const Theme &theme, uint32_t behind)
{
    return mix(behind, theme.colors().outline, theme.skin.one_bit() ? 100 : 60);
}

uint32_t lightly_pressed(const Theme &theme, uint32_t behind)
{
    return mix(behind, theme.colors().background.on, 8);
}

uint32_t row_pressed(const Theme &theme, uint32_t behind)
{
    return mix(behind, theme.colors().background.on, theme.skin.states.pressed_mix / 2 + 4);
}

uint32_t card_pressed(const Theme &theme, const Look &card)
{
    return mix(card.fill, card.ink, theme.skin.states.pressed_mix);
}

uint32_t position_handle(const Theme &theme)
{
    return theme.skin.one_bit() ? 0xFFFFFF : readable(theme.colors().background.on, theme.colors().primary.color, 1.5f);
}

uint32_t past_bar(const Theme &theme, Tone tone, uint32_t behind)
{
    return mix(behind, readable(tone_color(theme, tone), behind, 3), 45);
}

uint32_t area_color(const Theme &theme, Tone tone, uint32_t behind)
{
    return mix(behind, tone_color(theme, tone), 24);
}

uint32_t level_fill(const Theme &theme, Tone tone, uint32_t behind)
{
    return theme.skin.one_bit() ? 0 : mix(behind, readable(tone_color(theme, tone), behind, 3), 18);
}

HorizonColors horizon_colors(const Theme &theme, uint32_t behind)
{
    if (theme.skin.one_bit()) {
        return {0, 0xFFFFFF, 0xFFFFFF, 0, 0xFFFFFF};
    }
    const Colors &colors = theme.colors();
    const uint32_t sky = mix(behind, colors.primary.color, 45), ground = mix(behind, colors.background.on, 22);
    return {sky, ground, readable(colors.background.on, sky, 3), readable(colors.background.on, ground, 3), readable(colors.warning.color, sky, 2)};
}

uint32_t near_area(const Theme &theme, uint32_t behind)
{
    return theme.skin.one_bit() ? behind : mix(behind, readable(theme.colors().warning.color, behind, 3), 28);
}

uint32_t share_color(const Theme &theme, int index, uint32_t behind)
{
    if (theme.skin.one_bit()) {
        return 0xFFFFFF;
    }
    static constexpr Tone TONES[] = {Tone::Primary, Tone::Success, Tone::Warning, Tone::Danger, Tone::Neutral};
    const uint32_t full = readable(tone_color(theme, TONES[index % 5]), behind, 3);
    return index / 5 % 2 ? mix(full, behind, 45) : full;
}

// As what is dragged on a slider looks in this skin
CapLook cap_look(const Theme &theme, uint32_t color, uint32_t behind)
{
    const Colors &colors = theme.colors();
    CapLook look = {0xFFFFFF, 0xFFFFFF, readable(color, 0xFFFFFF, 2), false};
    if (theme.skin.thumb == Thumb::Ring) {
        look = {colors.surface.color, color, color, true};
    } else if (theme.skin.thumb == Thumb::Bar) {
        const uint32_t fill = theme.skin.surface == Surface::Glow ? colors.focus : colors.background.on;
        look = {fill, fill, colors.background.color, false};
    } else if (theme.skin.thumb == Thumb::Square) {
        look = {colors.background.on, colors.background.color, colors.background.color, false};
    }
    // Either what it is filled with or its edge has to be seen beside what is behind
    if (contrast(look.fill, behind) < 3) {
        look.edge = readable(look.edge, behind, 3);
    }
    return look;
}

Look knob_look(const Theme &theme, uint32_t behind)
{
    const Colors &colors = theme.colors();
    Look look;
    look.filled = true;
    look.border = 1;
    look.fill = theme.skin.one_bit() ? 0 : has_lines(theme) ? behind : colors.raised.color == behind ? mix(behind, colors.background.on, 10) : colors.raised.color;
    look.line = theme.skin.one_bit() ? 0xFFFFFF : has_lines(theme) ? readable(colors.outline, behind, 2) : mix(look.fill, colors.background.on, 14);
    look.ink = theme.skin.one_bit() ? 0xFFFFFF : readable(colors.background.on, look.fill);
    return look;
}

// On, it is lit, and more so with more. Off, it is only an edge, and what it keeps is a grey bar
CellColors cell_colors(const Theme &theme, uint32_t color, bool on, float amount, uint32_t behind)
{
    const Colors &colors = theme.colors();
    if (theme.skin.one_bit()) {
        return on ? CellColors{0xFFFFFF, 0xFFFFFF, 0, 0xFFFFFF, 0} : CellColors{0, 0xFFFFFF, 0xFFFFFF, 0, 0xFFFFFF};
    }
    const uint32_t empty = has_lines(theme) ? behind : colors.raised.color == behind ? mix(behind, colors.background.on, 10) : colors.raised.color;
    if (!on) {
        const uint32_t bar = readable(colors.muted, empty, 3);
        return {empty, readable(colors.outline, behind, 1.5f), bar, mix(empty, bar, 25), readable(colors.muted, empty)};
    }
    const uint32_t fill = mix(empty, color, 40 + to_whole(LV_CLAMP(0.0f, amount, 1.0f) * 60)), ink = readable(colors.background.on, fill);
    return {fill, readable(color, behind, 3), ink, mix(fill, ink, 30), ink};
}

uint32_t cell_ring(const Theme &theme, uint32_t fill)
{
    return readable(theme.colors().focus, fill, 3);
}

KeyColors key_colors(const Theme &theme, uint32_t behind)
{
    const Colors &colors = theme.colors();
    if (theme.skin.one_bit()) {
        return {0xFFFFFF, 0, 0, 0xFFFFFF, 0, 0xFFFFFF, 0, 0, 0, 0};
    }
    const bool dark = contrast(colors.background.color, 0xFFFFFF) > contrast(colors.background.on, 0xFFFFFF);
    const uint32_t light = dark ? colors.background.on : colors.background.color, deep = dark ? colors.background.color : colors.background.on;
    const uint32_t white = mix(light, deep, 6), black = mix(deep, light, 14), down = readable(colors.primary.color, white, 2);
    return {white, black, mix(white, deep, 70), down, readable(colors.primary.color, white, 3), readable(colors.primary.color, black, 3), readable(colors.muted, white), readable(colors.primary.on, down), mix(white, behind, 65), mix(black, behind, 65)};
}

CardColors card_colors(const Theme &theme, uint32_t behind)
{
    if (theme.skin.one_bit()) {
        return {0xFFFFFF, 0, 0, 0, 0, 0xFFFFFF, 0xFFFFFF};
    }
    const Colors &colors = theme.colors();
    const KeyColors keys = key_colors(theme, behind);
    const uint32_t face = mix(keys.white, 0xFFFFFF, 55), back = readable(colors.primary.color, face, 3);
    return {face, contrast(face, behind) < 1.5f ? readable(colors.outline, behind, 2) : mix(face, keys.black, 30), readable(keys.black, face, 7), readable(colors.danger.color, face, 4.5f), back, mix(back, face, 38), readable(colors.outline, behind, 2)};
}

uint32_t learning_color(const Theme &theme, uint32_t behind)
{
    return readable(theme.colors().warning.color, behind, 3);
}

uint32_t no_further(uint32_t ink, const Theme &theme, uint32_t ground)
{
    return mix(ink, ground, theme.skin.one_bit() ? 100 : 65);
}

uint32_t picker_line(const Theme &theme, uint32_t behind)
{
    return mix(behind, theme.colors().outline, 70);
}

Shade shade_of(const Skin &skin)
{
    return skin.surface == Surface::Paper ? Shade{0x3A2F1C, 20, 10, 3, false} : skin.surface == Surface::Glow ? Shade{0, 50, 14, 0, true} : Shade{};
}

Glow glow_of(const Skin &skin, bool held)
{
    return skin.states.focus == FocusMark::Glow ? Glow{skin.colors.primary.color, held ? 70 : 40, held ? 14 : 8, held ? 6 : 2} : Glow{};
}

ThumbShade thumb_shade(const Skin &skin)
{
    return skin.thumb == Thumb::Round ? ThumbShade{0, 35, 1} : ThumbShade{};
}

Shine tab_shine(const Skin &skin)
{
    return skin.surface == Surface::Glow ? Shine{25, 5} : Shine{};
}

int wheel_strength(const Theme &theme, float share)
{
    return theme.skin.one_bit() ? 100 : LV_CLAMP(35, 100 - static_cast<int>(share * (100 - WHEEL_FARTHEST)), 100);
}

Look wheel_window_look(const Theme &theme, uint32_t behind)
{
    const Colors &colors = theme.colors();
    const Surface surface = theme.skin.surface;
    Look look;
    look.filled = surface == Surface::Flat || surface == Surface::Chunky || surface == Surface::Glow;
    look.fill = !look.filled ? behind : behind == colors.raised.color ? colors.surface.color : colors.raised.color;
    look.border = look.filled ? 0 : thin(theme);
    look.line = colors.outline;
    look.ink = readable(colors.background.on, look.fill);
    return look;
}

uint32_t wheel_row(const Theme &theme, uint32_t behind, float share)
{
    return mix(behind, readable(theme.colors().muted, behind), wheel_strength(theme, share));
}

uint32_t lower_edge(uint32_t fill)
{
    return mix(fill, 0x000000, 38);
}

uint32_t skeleton_color(const Theme &theme, int swell)
{
    return mix(theme.colors().raised.color, theme.colors().muted, 36 * swell / SWELLS);
}

Scrim scrim(const Theme &theme)
{
    const uint32_t ground = theme.colors().background.color;
    if (theme.skin.one_bit() || theme.metrics.tiny) {
        return {ground, 100};
    }
    return {0x000000, contrast(ground, 0) > 10 ? 45 : 65};
}

int list_strength(const Theme &theme, float share)
{
    return theme.skin.one_bit() ? 100 : LV_CLAMP(62, 115 - static_cast<int>(share * 100 * 0.7f), 100);
}

lv_area_t Painter::place(Box box) const
{
    return {_x + box.x, _y + box.y, _x + box.x + box.w - 1, _y + box.y + box.h - 1};
}

void Painter::rect(Box box, int radius, uint32_t color, int percent)
{
    if (box.w <= 0 || box.h <= 0 || !shows(box)) {
        return;
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = radius;
    dsc.bg_color = lv_color_hex(color);
    dsc.bg_opa = strength(percent);
    const lv_area_t area = place(box);
    lv_draw_rect(_layer, &dsc, &area);
}

void Painter::frame(Box box, int radius, uint32_t color, int width, int percent)
{
    if (box.w <= 0 || box.h <= 0 || width <= 0 || !shows(box)) {
        return;
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = radius;
    dsc.bg_opa = LV_OPA_TRANSP;
    dsc.border_color = lv_color_hex(color);
    dsc.border_width = width;
    dsc.border_opa = strength(percent);
    const lv_area_t area = place(box);
    lv_draw_rect(_layer, &dsc, &area);
}

void Painter::dashes(Box box, uint32_t color, int width)
{
    const int dash = LV_MAX(3, 3 * width);
    for (const bool across : {true, false}) {
        const int all = across ? box.w : box.h, count = LV_MAX(1, (all + dash) / (2 * dash));       // As many as fit, beginning and ending at a corner
        for (int i = 0; i < count; i++) {
            const int at = count > 1 ? (all - dash) * i / (count - 1) : 0;
            for (const bool far : {false, true}) {
                rect(across ? Box{box.x + at, far ? box.bottom() - width : box.y, dash, width} : Box{far ? box.right() - width : box.x, box.y + at, width, dash}, 0, color);
            }
        }
    }
}

void Painter::disc(int cx, int cy, int radius, uint32_t color, int percent)
{
    // An odd size, so that it has a middle pixel, as the arcs around it do
    rect({cx - radius, cy - radius, 2 * radius + 1, 2 * radius + 1}, LV_RADIUS_CIRCLE, color, percent);
}

void Painter::circle(int cx, int cy, int radius, int width, uint32_t color)
{
    frame({cx - radius, cy - radius, 2 * radius + 1, 2 * radius + 1}, LV_RADIUS_CIRCLE, color, width);
}

void Painter::arc(int cx, int cy, int radius, int width, float from, float to, uint32_t color, bool round_ends)
{
    if (to - from < 0.5f || radius <= 0) {
        return;
    }
    if (to - from >= 359.5f) {
        circle(cx, cy, radius, width, color);
        return;
    }
    // Whole degrees are drawn, and arc_box() knows only some points of it
    const int beside = 4 + radius / 50 + (round_ends ? width : 0);
    const Box all = to - from > 90 ? Box{cx - radius, cy - radius, 2 * radius + 1, 2 * radius + 1} : arc_box(cx, cy, radius, from, to, beside);
    if (!shows(all) && (to - from > 90 || !shows(arc_box(cx, cy, LV_MAX(0, radius - width), from, to, beside + width)))) {
        return;
    }
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.opa = strength(100);
    dsc.rounded = round_ends;
    dsc.center = {_x + cx, _y + cy};
    dsc.radius = static_cast<uint16_t>(radius);
    // LVGL counts from three o'clock, and wants positive angles
    const int start = to_whole(from) + 270, end = to_whole(to) + 270;
    dsc.start_angle = start % 360;
    dsc.end_angle = end % 360;
    if (dsc.start_angle != dsc.end_angle) {
        lv_draw_arc(_layer, &dsc);
    }
}

void Painter::line(int x0, int y0, int x1, int y1, int width, uint32_t color, bool round_ends)
{
    if (!shows({LV_MIN(x0, x1) - width - 1, LV_MIN(y0, y1) - width - 1, LV_ABS(x1 - x0) + 2 * width + 3, LV_ABS(y1 - y0) + 2 * width + 3})) {
        return;
    }
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.opa = strength(100);
    dsc.round_start = dsc.round_end = round_ends && width > 2;
    dsc.p1 = {static_cast<lv_value_precise_t>(_x + x0), static_cast<lv_value_precise_t>(_y + y0)};
    dsc.p2 = {static_cast<lv_value_precise_t>(_x + x1), static_cast<lv_value_precise_t>(_y + y1)};
    lv_draw_line(_layer, &dsc);
}

void Painter::triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color)
{
    if ((x1 - x0) * (y2 - y0) == (x2 - x0) * (y1 - y0)) {
        return;                     // It has no inside
    }
    const int left = LV_MIN3(x0, x1, x2), top = LV_MIN3(y0, y1, y2);
    if (!shows({left - 1, top - 1, LV_MAX3(x0, x1, x2) - left + 3, LV_MAX3(y0, y1, y2) - top + 3})) {
        return;
    }
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.opa = strength(100);
    const int all[][2] = {{x0, y0}, {x1, y1}, {x2, y2}};
    for (int i = 0; i < 3; i++) {
        dsc.p[i] = {static_cast<lv_value_precise_t>(_x + all[i][0]), static_cast<lv_value_precise_t>(_y + all[i][1])};
    }
    lv_draw_triangle(_layer, &dsc);
}

void Painter::fade(Box box, uint32_t color, Side from)
{
    // In strips: LVGL's gradients with transparency shift the colour a little on 16-bit screens, and the edge shows
    const bool across = from == Side::Left || from == Side::Right, first = from == Side::Top || from == Side::Left;
    const int all = across ? box.w : box.h, each = LV_MAX(2, all / 16), before = opa;
    for (int at = 0; at < all; at += each) {
        const int thick = LV_MIN(each, all - at), start = first ? at : all - at - thick;
        opa = before * (all - at) / all;
        rect(across ? Box{box.x + start, box.y, thick, box.h} : Box{box.x, box.y + start, box.w, thick}, 0, color);
    }
    opa = before;
}

void Painter::blend(Box box, uint32_t from, uint32_t to, bool upright)
{
    if (box.w <= 0 || box.h <= 0 || !shows(box)) {
        return;
    }
    if (from == to) {
        rect(box, 0, from);
        return;
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = strength(100);
    dsc.bg_color = lv_color_hex(from);
    dsc.bg_grad.dir = upright ? LV_GRAD_DIR_VER : LV_GRAD_DIR_HOR;
    dsc.bg_grad.stops_count = 2;
    dsc.bg_grad.stops[0] = {lv_color_hex(upright ? to : from), LV_OPA_COVER, 0};
    dsc.bg_grad.stops[1] = {lv_color_hex(upright ? from : to), LV_OPA_COVER, 255};
    const lv_area_t area = place(box);
    lv_draw_rect(_layer, &dsc, &area);
}

Box arc_box(int cx, int cy, int radius, float from, float to, int margin)
{
    int left = cx + radius, top = cy + radius, right = cx - radius, bottom = cy - radius;
    for (float angle = LV_MIN(from, to);; angle += 15) {
        const float now = LV_MIN(angle, LV_MAX(from, to));
        const int x = circle_x(cx, static_cast<float>(radius), now), y = circle_y(cy, static_cast<float>(radius), now);
        left = LV_MIN(left, x), right = LV_MAX(right, x), top = LV_MIN(top, y), bottom = LV_MAX(bottom, y);
        if (angle >= LV_MAX(from, to)) {
            break;
        }
    }
    return {left - margin, top - margin, right - left + 2 * margin, bottom - top + 2 * margin};
}

// Small fonts often have only ASCII. What units need besides is written as well as it can be then, and not as an empty box
static std::string in_its_letters(const Face &face, const std::string &text)
{
    if (text.find('\xC2') == std::string::npos) {
        return text;
    }
    static constexpr struct {
        const char *sign, *instead;
        uint32_t letter;
    } SIGNS[] = {{"\xC2\xB0", "", 0xB0}, {"\xC2\xB2", "2", 0xB2}, {"\xC2\xB3", "3", 0xB3}, {"\xC2\xB5", "u", 0xB5}};
    std::string all = text;
    for (const auto &one : SIGNS) {
        lv_font_glyph_dsc_t glyph = {};
        if (all.find(one.sign) == std::string::npos || (lv_font_get_glyph_dsc(face.font, &glyph, one.letter, 0) && !glyph.is_placeholder)) {
            continue;
        }
        for (size_t at = all.find(one.sign); at != std::string::npos; at = all.find(one.sign, at)) {
            all.replace(at, 2, one.instead);
        }
    }
    return all;
}

void Painter::text(const Face &face, const std::string &text, Box box, Align align, uint32_t color)
{
    if (!face.font || text.empty() || box.w <= 0) {
        return;
    }
    const std::string shown = fit_text(face, in_its_letters(face, text), box.w, theme.text.cut);
    if (shown.empty()) {
        return;
    }
    const int width = text_width(face, shown);
    const int left = align == Align::Left ? box.x : align == Align::Right ? box.right() - width : box.x + (box.w - width) / 2;
    const int top = box.y + (box.h + face.cap + 1) / 2 - face.ascent;
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.text = shown.c_str();
    dsc.text_local = 1;         // LVGL draws later, and has to copy it
    dsc.font = face.font;
    dsc.color = lv_color_hex(color);
    dsc.opa = strength(100);
    dsc.flag = LV_TEXT_FLAG_EXPAND;
    const lv_area_t area = {_x + left, _y + top, _x + left + width + 1, _y + top + lv_font_get_line_height(face.font) - 1};
    lv_draw_label(_layer, &dsc, &area);
}

// LVGL turns a letter around a point on its baseline that is half of its advance to the right of its left edge. So that point is what has to be in the right place
void Painter::turned_text(const Face &face, const std::string &text, float cx, float cy, float degrees, uint32_t color)
{
    if (!face.font || text.empty()) {
        return;
    }
    if (degrees == 0) {
        const int width = text_width(face, text);
        this->text(face, text, {to_whole(cx - static_cast<float>(width) / 2), to_whole(cy - static_cast<float>(face.cap) / 2), width + 1, face.cap}, Align::Left, color);
        return;
    }
    const float across = std::cos(degrees / 57.29578f), down = std::sin(degrees / 57.29578f), low = static_cast<float>(face.cap) / 2;
    float pen = -static_cast<float>(text_width(face, text)) / 2;
    for (size_t at = 0; at < text.size();) {
        const uint32_t letter = next_letter(text.data(), text.size(), at);
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(face.font, &glyph, letter, 0)) {
            continue;
        }
        lv_draw_letter_dsc_t dsc;
        lv_draw_letter_dsc_init(&dsc);
        dsc.unicode = letter;
        dsc.font = face.font;
        dsc.color = lv_color_hex(color);
        dsc.opa = strength(100);
        dsc.rotation = to_whole(degrees * 10);
        const float along = pen + static_cast<float>(glyph.ofs_x) + static_cast<float>(glyph.adv_w) / 2;
        const lv_point_t point = {_x + to_whole(cx + along * across - low * down) - glyph.ofs_x, _y + to_whole(cy + along * down + low * across)};
        lv_draw_letter(_layer, &dsc, &point);
        pen += static_cast<float>(glyph.adv_w);
    }
}

void Painter::lines(const Face &face, const std::vector<std::string> &lines, Box box, Align align, uint32_t color)
{
    for (size_t i = 0; i < lines.size(); i++) {
        text(face, lines[i], {box.x, box.y + static_cast<int>(i) * face.line, box.w, face.cap}, align, color);
    }
}

void Painter::picture(const lv_image_dsc_t &picture, Box box, int radius)
{
    const int w = picture.header.w, h = picture.header.h;
    if (w <= 0 || h <= 0 || box.w <= 0 || box.h <= 0) {
        return;
    }
    lv_draw_image_dsc_t dsc;
    lv_draw_image_dsc_init(&dsc);
    dsc.src = &picture;
    dsc.opa = strength(100);
    dsc.clip_radius = radius;
    const int scale = LV_MAX(LV_SCALE_NONE * box.w / w, LV_SCALE_NONE * box.h / h);
    if (scale != LV_SCALE_NONE) {
        dsc.scale_x = dsc.scale_y = scale;
        dsc.pivot = {w / 2, h / 2};
    }
    const lv_area_t area = place({box.cx() - w / 2, box.cy() - h / 2, w, h});
    lv_draw_image(_layer, &dsc, &area);
}

void Painter::icon(const Icon &icon, int cx, int cy, int size, uint32_t color, float weight)
{
    int width = LV_MAX(1, to_whole((theme.metrics.tiny ? 1 : LV_MAX(2, theme.stroke())) * weight * (size > theme.px(52) ? 1.6f : 1)));
    const auto at = [&](int8_t v) { return to_whole((v - 12) * size / 24.0f); };
    int from_x = 0, from_y = 0;
    bool down = false;
    for (int i = 0; i < icon.length;) {
        const int8_t *step = icon.strokes + i;
        if (step[0] == icons::UP) {
            down = false;
            i++;
        } else if (step[0] == icons::WIDE) {
            width = LV_MAX(2, size * icons::WIDE_ON_GRID / icons::GRID);
            i++;
        } else if (step[0] == icons::ARC) {
            const int r = LV_MAX(1, to_whole(step[3] * size / 24.0f) + width / 2);
            arc(cx + at(step[1]), cy + at(step[2]), r, width, step[4] * 15 + 360, step[5] * 15 + 360, color, true);
            down = false;
            i += 6;
        } else if (step[0] == icons::DOT) {
            disc(cx + at(step[1]), cy + at(step[2]), LV_MAX(1, to_whole(step[3] * size / 24.0f)), color);
            down = false;
            i += 4;
        } else {
            const int x = cx + at(step[0]), y = cy + at(step[1]);
            if (down && (x != from_x || y != from_y)) {
                line(from_x, from_y, x, y, width, color);
            }
            from_x = x;
            from_y = y;
            down = true;
            i += 2;
        }
    }
}

Box Painter::box(Box box, int radius, const Look &look)
{
    const int edge = look.deep ? edge_height(theme) : 0;
    Box face = {box.x, box.y, box.w, box.h - edge};
    if (edge && look.filled) {
        if (look.pushed) {
            face.y += edge;
        }
        rect(box, radius, lower_edge(look.fill));
    }
    if (look.filled || look.border) {
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.radius = radius;
        dsc.bg_opa = look.filled ? strength(100) : static_cast<lv_opa_t>(LV_OPA_TRANSP);
        dsc.bg_color = lv_color_hex(look.fill);
        if (look.border) {
            dsc.border_width = look.border;
            dsc.border_color = lv_color_hex(look.line);
            dsc.border_opa = strength(100);
        }
        const Shade shade = shade_of(theme.skin);
        if (shade.percent && opa == 100 && (shade.own ? look.shines : look.deep && look.filled && !look.pushed)) {
            dsc.shadow_width = theme.px(static_cast<float>(shade.width));
            dsc.shadow_offset_y = theme.px(static_cast<float>(shade.down));
            dsc.shadow_color = lv_color_hex(shade.own ? look.fill : shade.color);
            dsc.shadow_opa = static_cast<lv_opa_t>(LV_OPA_COVER * shade.percent / 100);
        }
        const lv_area_t area = place(face);
        lv_draw_rect(_layer, &dsc, &area);
    }
    return face;
}

void Painter::track(Box box, float from, float to, uint32_t color)
{
    from = LV_CLAMP(0.0f, from, 1.0f);
    to = LV_CLAMP(from, to, 1.0f);
    const bool upright = box.h > box.w;
    const int length = upright ? box.h : box.w, thick = upright ? box.w : box.h;
    const uint32_t empty = theme.skin.track == Track::Thin ? theme.colors().outline : theme.colors().raised.color;
    const auto part = [&](float a, float b) {
        const int first = to_whole(a * length), last = to_whole(b * length);
        return upright ? Box{box.x, box.bottom() - last, box.w, last - first} : Box{box.x + first, box.y, last - first, box.h};
    };
    switch (theme.skin.track) {
    case Track::Segments: {
        const int step = LV_MAX(3, theme.metrics.tiny ? 4 : theme.px(12)), count = LV_MAX(1, (length + step / 3) / step);
        for (int i = 0; i < count; i++) {
            const float middle = (i + 0.5f) / count;
            const Box cell = part(static_cast<float>(i) / count, static_cast<float>(i + 1) / count);
            const int gap = LV_MAX(1, step / 3);
            const Box lit = upright ? Box{cell.x, cell.y + gap, cell.w, cell.h - gap} : Box{cell.x, cell.y, cell.w - gap, cell.h};
            rect(lit, 1, middle >= from && middle <= to ? color : empty);
        }
        break;
    }
    case Track::Hatched: {
        const int stroke = theme.metrics.tiny ? 1 : theme.px(2);
        frame(box, 0, theme.colors().outline, stroke);
        rect(part(from, to), 0, color);
        break;
    }
    default: {
        const int radius = theme.skin.control_round >= 30 ? thick / 2 : 1;
        rect(box, radius, empty);
        Box lit = part(from, to);
        if (to > from && (upright ? lit.h : lit.w) < thick && from <= 0) {      // Never smaller than its round end
            lit = upright ? Box{box.x, box.bottom() - thick, thick, thick} : Box{box.x, box.y, thick, thick};
        }
        rect(lit, radius, color);
        break;
    }
    }
}

void Painter::arc_track(int cx, int cy, int radius, int width, float start, float sweep, float from, float to, uint32_t color)
{
    from = LV_CLAMP(0.0f, from, 1.0f);
    to = LV_CLAMP(from, to, 1.0f);
    const Colors &colors = theme.colors();
    switch (theme.skin.track) {
    case Track::Segments: {
        const float around = 2 * 3.14159265f * radius * sweep / 360;
        const int count = LV_MAX(6, static_cast<int>(around / (theme.metrics.tiny ? 5 : theme.px(13))));
        const int thick = LV_MAX(1, theme.metrics.tiny ? 2 : theme.px(7));
        for (int i = 0; i <= count - (sweep >= 360 ? 1 : 0); i++) {
            const float at = static_cast<float>(i) / count, angle = start + sweep * at;
            const bool lit = to > from && at >= from - 0.001f && at <= to + 0.001f;
            line(circle_x(cx, radius - 1, angle), circle_y(cy, radius - 1, angle), circle_x(cx, radius - width, angle),
                 circle_y(cy, radius - width, angle), thick, lit ? color : colors.raised.color, false);
        }
        break;
    }
    case Track::Hatched: {
        const int stroke = theme.metrics.tiny ? 1 : theme.px(2);
        arc(cx, cy, radius, stroke, start, start + sweep, color, false);
        arc(cx, cy, radius - width + stroke, stroke, start, start + sweep, color, false);
        if (sweep < 360) {
            for (const float angle : {start, start + sweep}) {
                line(circle_x(cx, radius - 1, angle), circle_y(cy, radius - 1, angle), circle_x(cx, radius - width, angle),
                     circle_y(cy, radius - width, angle), stroke, color, false);
            }
        }
        arc(cx, cy, radius, width, start + sweep * from, start + sweep * to, color, false);
        break;
    }
    default: {
        const bool round_ends = theme.skin.control_round >= 30;
        const uint32_t empty = theme.skin.track == Track::Thin ? colors.outline : colors.raised.color;
        arc(cx, cy, radius, width, start, start + sweep, empty, round_ends);
        arc(cx, cy, radius, width, start + sweep * from, start + sweep * to, color, round_ends);
        break;
    }
    }
}

void Painter::thumb(int cx, int cy, int size, uint32_t color, bool upright)
{
    const int half = size / 2;
    const Colors &colors = theme.colors();
    switch (theme.skin.thumb) {
    case Thumb::Round:
        if (const ThumbShade shade = thumb_shade(theme.skin); shade.percent) {
            disc(cx, cy + theme.px(static_cast<float>(shade.down)), half, shade.color, shade.percent);
        }
        disc(cx, cy, half, 0xFFFFFF);
        if (theme.skin.surface == Surface::Chunky) {
            disc(cx, cy, half / 3, color);
        }
        break;
    case Thumb::Ring:
        disc(cx, cy, half, color);
        disc(cx, cy, half - LV_MAX(2, theme.px(5)), colors.surface.color);
        break;
    case Thumb::Bar: {
        const int thick = LV_MAX(3, size / 3);
        const Box bar = upright ? Box{cx - thick / 2, cy - half, thick, size} : Box{cx - half, cy - thick / 2, size, thick};
        rect(bar, theme.px(2), theme.skin.surface == Surface::Glow ? colors.focus : colors.background.on);
        break;
    }
    case Thumb::Square: {
        const int thick = LV_MAX(5, size * 2 / 3);
        const Box block = upright ? Box{cx - thick / 2, cy - half, thick, size} : Box{cx - half, cy - thick / 2, size, thick};
        rect(block, 0, colors.background.color);
        const int stroke = theme.metrics.tiny ? 1 : theme.stroke();
        rect(block.inset(stroke), 0, colors.background.on);
        if (!theme.metrics.tiny) {
            rect(block.inset(2 * stroke), 0, colors.background.color);
        }
        break;
    }
    }
}

void Painter::spinner(int cx, int cy, int radius, uint32_t color, float turn)
{
    const int width = LV_MAX(theme.metrics.tiny ? 1 : 2, radius / (theme.skin.surface == Surface::Chunky ? 3 : 5));
    if (theme.skin.track == Track::Segments || theme.skin.one_bit()) {      // Steps, as in a terminal
        const int now = static_cast<int>(turn * 8) & 7;
        for (int i = 0; i < 8; i++) {
            const int age = (now - i + 8) & 7;
            const int before = opa;
            opa = theme.skin.one_bit() ? (age > 4 ? 0 : opa) : opa * (100 - age * 11) / 100;
            line(circle_x(cx, radius - 1, i * 45.0f), circle_y(cy, radius - 1, i * 45.0f), circle_x(cx, radius * 0.55f, i * 45.0f),
                 circle_y(cy, radius * 0.55f, i * 45.0f), width, color, false);
            opa = before;
        }
        return;
    }
    arc(cx, cy, radius, width, turn * 360 + 360, turn * 360 + 630, color, theme.skin.control_round >= 30);
}

void Painter::focus(Box box, int radius, bool held)
{
    const uint32_t color = theme.colors().focus;
    const bool tiny = theme.metrics.tiny;
    const int gap = tiny ? 1 : theme.px(3), width = tiny ? 1 : theme.px(held ? 6 : 3);
    const Box around = box.inset(-gap - width);
    const int round = radius ? radius + gap + width : 0;
    switch (theme.skin.states.focus) {
    case FocusMark::Ring:
        frame(around, round, color, width);
        break;
    case FocusMark::Glow: {
        const Glow glow = glow_of(theme.skin, held);
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.radius = round;
        dsc.bg_opa = LV_OPA_TRANSP;
        dsc.border_color = lv_color_hex(color);
        dsc.border_width = theme.px(static_cast<float>(glow.line));
        dsc.border_opa = LV_OPA_COVER;
        dsc.shadow_width = theme.px(static_cast<float>(glow.width));
        dsc.shadow_color = lv_color_hex(glow.color);
        dsc.shadow_opa = static_cast<lv_opa_t>(LV_OPA_COVER * glow.percent / 100);
        const lv_area_t area = place(around);
        lv_draw_rect(_layer, &dsc, &area);
        break;
    }
    case FocusMark::Corners: {
        if (held) {
            frame(around, 0, color, tiny ? 1 : theme.px(3));
            break;
        }
        const int arm = LV_MIN(LV_MIN(around.w, around.h) / 3, tiny ? 4 : theme.px(16)), thick = tiny ? 1 : theme.px(3);
        for (const bool right : {false, true}) {
            for (const bool low : {false, true}) {
                const int x = right ? around.right() : around.x, y = low ? around.bottom() : around.y;
                rect({right ? x - arm : x, low ? y - thick : y, arm, thick}, 0, color);
                rect({right ? x - thick : x, low ? y - arm : y, thick, arm}, 0, color);
            }
        }
        break;
    }
    }
}

void Painter::veil(Box box)
{
    const int step = theme.metrics.tiny ? 1 : 2;
    if (box.h < 4 * step && box.w > box.h) {            // Rows would cover all of a thin line, or nothing of it. So it gets gaps
        for (int x = box.x + step; x < box.right(); x += 2 * step) {
            rect({x, box.y, LV_MIN(step, box.right() - x), box.h}, 0, theme.colors().background.color);
        }
        return;
    }
    for (int y = box.y; y < box.bottom(); y += 2 * step) {
        rect({box.x, y, box.w, step}, 0, theme.colors().background.color);
    }
}

} // namespace arx
