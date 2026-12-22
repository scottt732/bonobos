#include "../paint.hpp"

#include <cmath>

namespace kit {

static constexpr float RADIANS = 3.14159265f / 180;

int circle_x(int cx, float radius, float degrees)
{
    return cx + static_cast<int>(lroundf(sinf(degrees * RADIANS) * radius));
}

int circle_y(int cy, float radius, float degrees)
{
    return cy - static_cast<int>(lroundf(cosf(degrees * RADIANS) * radius));
}

int edge_height(const Theme &theme)
{
    return theme.skin.surface == Surface::Chunky && !theme.metrics.tiny ? theme.px(6) : 0;
}

int focus_reach(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : theme.px(theme.skin.states.focus == FocusMark::Glow ? 18 : 10);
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

lv_area_t Painter::place(Box box) const
{
    return {_x + box.x, _y + box.y, _x + box.x + box.w - 1, _y + box.y + box.h - 1};
}

void Painter::rect(Box box, int radius, uint32_t color, int percent)
{
    if (box.w <= 0 || box.h <= 0) {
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
    if (box.w <= 0 || box.h <= 0 || width <= 0) {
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
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = lv_color_hex(color);
    dsc.width = width;
    dsc.opa = strength(100);
    dsc.rounded = round_ends;
    dsc.center = {_x + cx, _y + cy};
    dsc.radius = static_cast<uint16_t>(radius);
    // LVGL counts from three o'clock, and wants positive angles
    const int start = static_cast<int>(lroundf(from)) + 270, end = static_cast<int>(lroundf(to)) + 270;
    dsc.start_angle = start % 360;
    dsc.end_angle = end % 360;
    if (dsc.start_angle != dsc.end_angle) {
        lv_draw_arc(_layer, &dsc);
    }
}

void Painter::line(int x0, int y0, int x1, int y1, int width, uint32_t color, bool round_ends)
{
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

void Painter::text(const Face &face, const std::string &text, Box box, Align align, uint32_t color)
{
    if (!face.font || text.empty() || box.w <= 0) {
        return;
    }
    const std::string shown = fit_text(face, text, box.w, theme.text.cut);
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
    int width = LV_MAX(1, static_cast<int>(lroundf((theme.metrics.tiny ? 1 : LV_MAX(2, theme.stroke())) * weight * (size > theme.px(52) ? 1.6f : 1))));
    const auto at = [&](int8_t v) { return static_cast<int>(lroundf((v - 12) * size / 24.0f)); };
    int from_x = 0, from_y = 0;
    bool down = false;
    for (int i = 0; i < icon.length;) {
        const int8_t *step = icon.strokes + i;
        if (step[0] == icons::UP) {
            down = false;
            i++;
        } else if (step[0] == icons::WIDE) {
            width = LV_MAX(2, size / 6);
            i++;
        } else if (step[0] == icons::ARC) {
            const int r = LV_MAX(1, static_cast<int>(lroundf(step[3] * size / 24.0f)) + width / 2);
            arc(cx + at(step[1]), cy + at(step[2]), r, width, step[4] * 15 + 360, step[5] * 15 + 360, color, true);
            down = false;
            i += 6;
        } else if (step[0] == icons::DOT) {
            disc(cx + at(step[1]), cy + at(step[2]), LV_MAX(1, static_cast<int>(lroundf(step[3] * size / 24.0f))), color);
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
        rect(box, radius, mix(look.fill, 0x000000, 38));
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
        if (theme.skin.surface == Surface::Paper && look.deep && look.filled && !look.pushed && opa == 100) {
            dsc.shadow_width = theme.px(10);
            dsc.shadow_offset_y = theme.px(3);
            dsc.shadow_color = lv_color_hex(0x3A2F1C);
            dsc.shadow_opa = LV_OPA_20;
        } else if (theme.skin.surface == Surface::Glow && look.shines && opa == 100) {
            dsc.shadow_width = theme.px(14);
            dsc.shadow_color = lv_color_hex(look.fill);
            dsc.shadow_opa = LV_OPA_50;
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
        const int first = static_cast<int>(lroundf(a * length)), last = static_cast<int>(lroundf(b * length));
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
        disc(cx, cy + theme.px(1), half, 0x000000, 35);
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
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.radius = round;
        dsc.bg_opa = LV_OPA_TRANSP;
        dsc.border_color = lv_color_hex(color);
        dsc.border_width = held ? width : theme.px(2);
        dsc.border_opa = LV_OPA_COVER;
        dsc.shadow_width = theme.px(held ? 14 : 8);
        dsc.shadow_color = lv_color_hex(theme.colors().primary.color);
        dsc.shadow_opa = held ? LV_OPA_70 : LV_OPA_40;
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
    for (int y = box.y; y < box.bottom(); y += 2 * step) {
        rect({box.x, y, box.w, step}, 0, theme.colors().background.color);
    }
}

} // namespace kit
