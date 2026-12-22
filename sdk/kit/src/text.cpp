#include "../text.hpp"

#include <cmath>
#include <cstdio>

namespace kit {

uint32_t next_letter(const char *text, size_t length, size_t &at)
{
    const auto byte = [&](size_t i) { return static_cast<uint8_t>(text[i]); };
    const uint8_t first = byte(at++);
    if (first < 0x80) {
        return first;
    }
    const int more = first >= 0xF8 ? 0 : first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC2 ? 1 : 0;
    if (more == 0) {
        return 0xFFFD;
    }
    uint32_t letter = first & (0x3F >> more);
    size_t next = at;
    for (int i = 0; i < more; i++, next++) {
        if (next >= length || (byte(next) & 0xC0) != 0x80) {
            return 0xFFFD;
        }
        letter = letter << 6 | (byte(next) & 0x3F);
    }
    at = next;
    return letter;
}

int text_width(const Face &face, const char *text, size_t length)
{
    int width = 0;
    size_t at = 0;
    uint32_t letter = length ? next_letter(text, length, at) : 0;
    while (letter) {
        const uint32_t next = at < length ? next_letter(text, length, at) : 0;
        width += lv_font_get_glyph_width(face.font, letter, next);
        letter = next;
    }
    return width;
}

// How many bytes of the text fit, in whole letters
static size_t fitting(const Face &face, const char *text, size_t length, int width)
{
    int used = 0;
    size_t at = 0;
    while (at < length) {
        const size_t before = at;
        const uint32_t letter = next_letter(text, length, at);
        size_t ahead = at;
        const uint32_t next = at < length ? next_letter(text, length, ahead) : 0;
        used += lv_font_get_glyph_width(face.font, letter, next);
        if (used > width) {
            return before;
        }
    }
    return length;
}

std::string fit_text(const Face &face, const std::string &text, int width, TextRules::Cut cut)
{
    if (text_width(face, text) <= width) {
        return text;
    }
    const std::string dots = cut == TextRules::Cut::Dots ? "..." : "";
    const int rest = width - text_width(face, dots);
    if (rest < 0) {
        return {};
    }
    size_t end = fitting(face, text.data(), text.size(), rest);
    while (end > 0 && text[end - 1] == ' ') {
        end--;
    }
    return text.substr(0, end) + dots;
}

std::vector<std::string> wrap_text(const Face &face, const std::string &text, int width, int max_lines)
{
    std::vector<std::string> lines;
    size_t at = 0;
    while (at < text.size() && static_cast<int>(lines.size()) < max_lines) {
        size_t end = text.find('\n', at);
        const bool broken = end != std::string::npos;
        if (!broken) {
            end = text.size();
        }
        if (static_cast<int>(lines.size()) == max_lines - 1) {
            std::string rest = text.substr(at, end - at);
            if (broken && end + 1 < text.size()) {
                rest += "...";
            }
            lines.push_back(fit_text(face, rest, width));
            break;
        }
        size_t fits = at + fitting(face, text.data() + at, end - at, width);
        if (fits >= end) {
            lines.push_back(text.substr(at, end - at));
            at = end + (broken ? 1 : 0);
            continue;
        }
        size_t space = fits;
        while (space > at && text[space] != ' ') {
            space--;
        }
        if (space > at) {
            fits = space;
        } else if (fits == at) {
            next_letter(text.data(), text.size(), fits);        // Not even one letter fits: go on anyway
        }
        lines.push_back(text.substr(at, fits - at));
        at = fits;
        while (at < end && text[at] == ' ') {
            at++;
        }
    }
    return lines;
}

std::string capitals(const std::string &text)
{
    std::string out = text;
    for (char &letter : out) {
        if (letter >= 'a' && letter <= 'z') {
            letter = static_cast<char>(letter - 'a' + 'A');
        }
    }
    return out;
}

std::string number_text(float value, float step, const std::string &unit)
{
    int digits = 0;
    float whole = 1;
    for (float rest = step; digits < 3 && fabsf(rest - roundf(rest)) > 0.001f; digits++) {
        rest *= 10;
        whole *= 10;
    }
    if (fabsf(value) * whole < 0.5f) {
        value = 0;      // Not "-0"
    }
    char text[48];
    snprintf(text, sizeof(text), "%.*f", digits, static_cast<double>(value));
    const bool close = unit.empty() || unit == "%" || unit[0] == '\xC2';     // 50%, 21°, but 5 min
    return std::string(text) + (close ? "" : " ") + unit;
}

} // namespace kit
