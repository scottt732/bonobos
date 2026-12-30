#include "colour_paint.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

Band hue_band()
{
    return {{0xFF0000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0x0000FF, 0xFF00FF, 0xFF0000}, false, true};
}

uint32_t chequer(bool dark)
{
    return dark ? 0xA6A6A6 : 0xF2F2F2;
}

int chequer_size(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : LV_MAX(3, theme.px(9));
}

static int round_of(const Theme &theme, Box box)
{
    const int thick = LV_MIN(box.w, box.h);
    return theme.skin.control_round >= 30 ? thick / 2 : LV_MIN(theme.px(3), thick / 2);
}

static Box part_of(Box box, bool upright, int from, int to)       // Pixels along it
{
    return upright ? Box{box.x, box.bottom() - to, box.w, to - from} : Box{box.x + from, box.y, to - from, box.h};
}

// Colours at equal distances, with round ends in the first and the last one
static void paint_colors(Painter &p, Box box, const std::vector<uint32_t> &colors, int radius)
{
    const bool upright = box.h > box.w;
    const int all = upright ? box.h : box.w, inner = all - 2 * radius, count = static_cast<int>(colors.size()) - 1;
    if (count <= 0 || inner <= 0) {
        p.rect(box, radius, colors.empty() ? 0 : colors[0]);
        return;
    }
    if (radius) {
        p.rect(part_of(box, upright, 0, 2 * radius), radius, colors.front());
        p.rect(part_of(box, upright, all - 2 * radius, all), radius, colors.back());
    }
    for (int i = 0; i < count; i++) {
        p.blend(part_of(box, upright, radius + inner * i / count, radius + inner * (i + 1) / count), colors[static_cast<size_t>(i)], colors[static_cast<size_t>(i) + 1], upright);
    }
}

// How far the sides of a box with round corners are in, in a row or a column this far from its end
static int corner(int radius, int from_end)
{
    if (from_end >= radius) {
        return 0;
    }
    const float up = static_cast<float>(radius) - static_cast<float>(from_end) - 0.5f, r = static_cast<float>(radius);
    return radius - static_cast<int>(floorf(sqrtf(LV_MAX(0.0f, r * r - up * up))));
}

void paint_over_chequers(Painter &p, Box box, int radius, uint32_t rgb, float from, float to)
{
    const bool upright = box.h > box.w;
    const int all = upright ? box.h : box.w, inner = LV_MAX(1, all - 2 * radius), each = chequer_size(p.theme);
    const auto seen = [&](bool dark, int at) {              // `at`: pixels along it
        const float share = from + (to - from) * LV_CLAMP(0.0f, static_cast<float>(at - radius) / static_cast<float>(inner), 1.0f);
        return colour::over(colour::with_alpha(rgb, to_whole(255 * share)), chequer(dark));
    };
    radius = LV_MIN(radius, LV_MIN(box.w, box.h) / 2);
    if (from == to) {
        p.rect(box, radius, seen(false, 0));
    } else {
        paint_colors(p, box, {seen(false, 0), seen(false, all)}, radius);
    }
    if (from >= 1 && to >= 1) {
        return;
    }
    const auto dark = [&](int x, int y, int w, int h) {
        const int along = upright ? box.h - y - h : x;
        p.blend({box.x + x, box.y + y, w, h}, seen(true, along), seen(true, along + (upright ? h : w)), upright);
    };
    for (int row = 0; row * each < box.h; row++) {
        for (int column = row & 1; column * each < box.w; column += 2) {
            const int x = column * each, y = row * each, w = LV_MIN(each, box.w - x), h = LV_MIN(each, box.h - y);
            const int edge = LV_MIN(y, box.h - y - h), in = corner(radius, edge);
            if (x >= in && x + w <= box.w - in) {
                dark(x, y, w, h);
                continue;
            }
            for (int line = y; line < y + h; line++) {      // Row by row around the corners
                const int cut = corner(radius, LV_MIN(line, box.h - 1 - line)), left = LV_MAX(x, cut), right = LV_MIN(x + w, box.w - cut);
                if (left < right) {
                    dark(left, line, right - left, 1);
                }
            }
        }
    }
}

// Black and white squares that something white covers more and more, or the marks of a scale
static void paint_one_bit(Painter &p, Box box, const Band &band)
{
    const Theme &t = p.theme;
    const bool upright = box.h > box.w, tiny = t.metrics.tiny;
    const int line = tiny ? 1 : t.px(2), all = upright ? box.h : box.w, thick = upright ? box.w : box.h;
    const auto piece = [&](int from, int to, int high) {
        const Box one = part_of(box, upright, from, to);
        return upright ? Box{one.right() - high, one.y, high, one.h} : Box{one.x, one.bottom() - high, one.w, high};
    };
    p.rect(box, 0, 0x000000);
    if (band.hues) {
        for (int i = 0; i <= 12; i++) {
            const int at = i * (all - line) / 12;
            p.rect(piece(at, at + line, i % 2 ? thick / 2 : thick), 0, 0xFFFFFF);
        }
    } else {
        const int each = chequer_size(t);
        for (int from = 0; from < all; from += each) {
            const int to = LV_MIN(all, from + each), high = LV_CLAMP(0, thick * (from + to) / (2 * all), thick);
            if (band.clear) {
                for (int up = (from / each) % 2 * each; up < thick - high; up += 2 * each) {
                    const Box one = part_of(box, upright, from, to);
                    const int tall = LV_MIN(each, thick - high - up);
                    p.rect(upright ? Box{one.x + up, one.y, tall, one.h} : Box{one.x, one.y + up, one.w, tall}, 0, 0xFFFFFF);
                }
            }
            p.rect(piece(from, to, high), 0, 0xFFFFFF);
        }
    }
    p.frame(box, 0, 0xFFFFFF, line);
}

void paint_band(Painter &p, Box box, const Band &band)
{
    const Theme &t = p.theme;
    if (t.skin.one_bit()) {
        paint_one_bit(p, box, band);
    } else if (band.clear) {
        paint_over_chequers(p, box, round_of(t, box), band.colors.empty() ? 0 : band.colors[0], 0, 1);
    } else {
        paint_colors(p, box, band.colors, round_of(t, box));
    }
}

lv_point_t band_point(const Theme &theme, Box box, float share)
{
    const bool upright = box.h > box.w;
    const int radius = round_of(theme, box), at = radius + to_whole(LV_CLAMP(0.0f, share, 1.0f) * static_cast<float>((upright ? box.h : box.w) - 2 * radius));
    return upright ? lv_point_t{box.cx(), box.bottom() - at} : lv_point_t{box.x + at, box.cy()};
}

float band_share(const Theme &theme, Box box, int x, int y)
{
    const bool upright = box.h > box.w;
    const int radius = round_of(theme, box), at = upright ? box.bottom() - y : x - box.x;
    return LV_CLAMP(0.0f, static_cast<float>(at - radius) / static_cast<float>(LV_MAX(1, (upright ? box.h : box.w) - 2 * radius)), 1.0f);
}

int handle_radius(const Theme &theme, int wide)
{
    return theme.metrics.tiny ? 3 : wide * 62 / 100;
}

void paint_handle(Painter &p, int x, int y, int radius, uint32_t fill, bool held, int room)
{
    const Theme &t = p.theme;
    const bool tiny = t.metrics.tiny;
    p.disc(x, y, radius + (tiny ? 1 : t.px(5)), t.skin.one_bit() ? 0 : 0x101010);
    p.disc(x, y, radius + (tiny ? 0 : t.px(3)), 0xFFFFFF);
    if (!t.skin.one_bit()) {
        p.disc(x, y, radius - t.px(1), fill);
    }
    if (held) {
        p.circle(x, y, LV_MIN(radius + (tiny ? 2 : t.px(9)), LV_MAX(radius, room)), tiny ? 1 : t.px(3), t.colors().focus);
    }
}

std::string color_words(uint32_t rgba)
{
    return colour::alpha_of(rgba) == 255 ? colour::rgb_text(colour::rgb_of(rgba)) : colour::rgba_text(rgba);
}

void paint_swatch(Painter &p, Box box, int radius, uint32_t rgba, uint32_t behind, bool words)
{
    const Theme &t = p.theme;
    const uint32_t rgb = colour::rgb_of(rgba);
    const float share = static_cast<float>(colour::alpha_of(rgba)) / 255;
    if (!t.skin.one_bit()) {
        paint_over_chequers(p, box, radius, rgb, share, share);
        p.frame(box, radius, readable(t.colors().outline, behind, 2), LV_MAX(1, t.px(2)));
        return;
    }
    const bool tiny = t.metrics.tiny;
    const int line = tiny ? 1 : t.px(2);
    const Box low = words ? Box{box.x, box.bottom() - box.h / 4, box.w, box.h / 4} : box;
    p.rect(box, 0, 0x000000);
    if (share < 1) {                            // The part of it that covers them
        const int each = chequer_size(t), covered = to_whole(share * static_cast<float>(box.w));
        for (int y = 0; y < low.h; y += each) {
            for (int x = y / each % 2 * each; x < box.w; x += 2 * each) {
                p.rect({box.x + x, low.y + y, LV_MIN(each, box.w - x), LV_MIN(each, low.h - y)}, 0, 0xFFFFFF);
            }
        }
        p.rect({box.x, low.y, covered, low.h}, 0, 0xFFFFFF);
    } else if (!words) {
        p.rect(box, 0, 0xFFFFFF);
    }
    if (words) {
        p.text(t.fonts.small, color_words(rgba), {box.x + 2 * line, box.y, box.w - 4 * line, share < 1 ? box.h - low.h : box.h}, Align::Center, 0xFFFFFF);
    }
    p.frame(box, 0, 0xFFFFFF, line);
}

} // namespace arx
