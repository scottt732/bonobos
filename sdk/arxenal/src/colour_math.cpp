#include "../colour_math.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

namespace colour {

static int hex_value(char letter)
{
    return letter >= '0' && letter <= '9' ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : letter >= 'A' && letter <= 'F' ? letter - 'A' + 10 : -1;
}

bool parse(const std::string &text, uint32_t &rgba, Form *form)
{
    const size_t start = !text.empty() && text[0] == '#' ? 1 : 0, digits = text.size() - start;
    if (digits != 3 && digits != 4 && digits != 6 && digits != 8) {
        return false;
    }
    const bool brief = digits <= 4;
    uint32_t all = 0;
    for (size_t i = start; i < text.size(); i++) {
        const int value = hex_value(text[i]);
        if (value < 0) {
            return false;
        }
        all = brief ? all << 8 | static_cast<uint32_t>(value * 17) : all << 4 | static_cast<uint32_t>(value);
    }
    const bool alpha = digits == 4 || digits == 8;
    rgba = alpha ? all : with_alpha(all, 255);
    if (form) {
        *form = brief ? (alpha ? Form::Rgba : Form::Rgb) : alpha ? Form::RrGgBbAa : Form::RrGgBb;
    }
    return true;
}

bool has_alpha(Form form)
{
    return form == Form::Rgba || form == Form::RrGgBbAa;
}

static std::string hex(uint32_t value, int digits, int step)
{
    std::string out = "#";
    for (int i = digits - 1; i >= 0; i--) {
        out += "0123456789abcdef"[value >> (4 * step * i) & 15];
    }
    return out;
}

std::string text(uint32_t rgba, Form form)
{
    const bool brief = form == Form::Rgb || form == Form::Rgba, twice = (rgba >> 4 & 0x0F0F0F0F) == (rgba & 0x0F0F0F0F);
    const bool alpha = has_alpha(form) || alpha_of(rgba) != 255;
    if (brief && twice) {
        return alpha ? hex(rgba, 4, 2) : hex(rgb_of(rgba), 3, 2);
    }
    return alpha ? rgba_text(rgba) : rgb_text(rgb_of(rgba));
}

std::string rgb_text(uint32_t rgb)
{
    return hex(rgb, 6, 1);
}

std::string rgba_text(uint32_t rgba)
{
    return hex(rgba, 8, 1);
}

int percent_of(int alpha)
{
    return (std::clamp(alpha, 0, 255) * 100 + 127) / 255;
}

int alpha_at(int percent)
{
    return (std::clamp(percent, 0, 100) * 255 + 50) / 100;
}

struct Parts {
    float r, g, b, most, least;
};

static Parts parts_of(uint32_t rgb)
{
    Parts p{};
    p.r = static_cast<float>(rgb >> 16 & 255) / 255;
    p.g = static_cast<float>(rgb >> 8 & 255) / 255;
    p.b = static_cast<float>(rgb & 255) / 255;
    p.most = std::max(p.r, std::max(p.g, p.b));
    p.least = std::min(p.r, std::min(p.g, p.b));
    return p;
}

static float hue_of(const Parts &p)
{
    const float span = p.most - p.least;
    if (span <= 0) {
        return 0;
    }
    const float sixth = p.most == p.r ? (p.g - p.b) / span : p.most == p.g ? 2 + (p.b - p.r) / span : 4 + (p.r - p.g) / span;
    const float hue = sixth < 0 ? 60 * (sixth + 6) : 60 * sixth;
    return hue >= 360 ? 0 : hue;
}

static float share(float value)          // From 0 to 1, whatever it was
{
    return value > 0 ? std::min(value, 1.0f) : 0;
}

// From the least part to the most, by the hue
static uint32_t from_hue(float hue, float least, float most)
{
    hue = std::fmod(std::isfinite(hue) ? hue : 0, 360.0f);
    hue = hue < 0 ? hue + 360 : hue;
    const auto part = [&](float at) {           // 1 around its own hue, 0 on the other side
        const float away = std::fabs(hue - at), near = away > 180 ? 360 - away : away;
        const float value = least + (most - least) * share(2 - near / 60);
        return static_cast<uint32_t>(std::lround(255 * share(value)));
    };
    return part(0) << 16 | part(120) << 8 | part(240);
}

Hsv to_hsv(uint32_t rgb)
{
    const Parts p = parts_of(rgb);
    return {hue_of(p), p.most > 0 ? share((p.most - p.least) / p.most) : 0, p.most};
}

Hsl to_hsl(uint32_t rgb)
{
    const Parts p = parts_of(rgb);
    const float sum = p.most + p.least, room = sum <= 1 ? sum : 2 - sum;
    return {hue_of(p), p.most > p.least ? share((p.most - p.least) / room) : 0, sum / 2};
}

uint32_t from_hsv(const Hsv &color)
{
    const float s = share(color.s), v = share(color.v);
    return from_hue(color.h, v * (1 - s), v);
}

uint32_t from_hsl(const Hsl &color)
{
    const float s = share(color.s), l = share(color.l);
    const float reach = s * std::min(l, 1 - l);
    return from_hue(color.h, l - reach, l + reach);
}

uint32_t over(uint32_t rgba, uint32_t ground)
{
    const uint32_t rgb = rgb_of(rgba), alpha = rgba & 255;
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        out |= ((rgb >> shift & 255) * alpha + (ground >> shift & 255) * (255 - alpha) + 127) / 255 << shift;
    }
    return out;
}

// By WCAG's contrast: both read equally well where (1 + 0.05) / (light + 0.05) is (light + 0.05) / 0.05
uint32_t ink_on(uint32_t rgb)
{
    const auto linear = [&](int shift) {
        const float x = static_cast<float>(rgb >> shift & 255) / 255;
        return x * (x * (x * 0.305306011f + 0.682171111f) + 0.012522878f);     // As in theme.cpp
    };
    const float light = 0.2126f * linear(16) + 0.7152f * linear(8) + 0.0722f * linear(0) + 0.05f;
    return light * light < 1.05f * 0.05f ? 0xFFFFFF : 0x000000;
}

} // namespace colour

} // namespace arx
