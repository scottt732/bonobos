#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>
#include "lvgl.h"

// A pretend device: a display, a finger, and a clock that only moves when told
namespace sim {

inline uint32_t now = 1;
inline int width, height;
inline bool one_bit;
inline std::vector<uint16_t> pixels;
inline lv_display_t *display;
inline lv_point_t finger;
inline bool down;
inline std::vector<char> ttf;
inline std::vector<uint8_t> buffer;

inline void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    const auto *from = reinterpret_cast<const uint16_t *>(data);
    for (int y = area->y1; y <= area->y2; y++) {
        for (int x = area->x1; x <= area->x2; x++) {
            pixels[static_cast<size_t>(y * width + x)] = *from++;
        }
    }
    lv_display_flush_ready(display);
}

inline void start(int w, int h, const char *font_file)
{
    if (!lv_is_initialized()) {
        lv_init();
        lv_tick_set_cb([] { return now; });
        if (font_file) {
            std::ifstream file(font_file, std::ios::binary);
            ttf.assign(std::istreambuf_iterator<char>(file), {});
        }
    }
    width = w;
    height = h;
    pixels.assign(static_cast<size_t>(w * h), 0);
    buffer.assign(static_cast<size_t>(w * h * 2), 0);
    if (!display) {
        display = lv_display_create(w, h);
        lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
        lv_display_set_flush_cb(display, flush);
        lv_indev_t *touch = lv_indev_create();
        lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(touch, [](lv_indev_t *, lv_indev_data_t *data) {
            data->point = finger;
            data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        });
    }
    finger = {};
    lv_display_set_resolution(display, w, h);
    lv_display_set_buffers(display, buffer.data(), nullptr, static_cast<uint32_t>(buffer.size()), LV_DISPLAY_RENDER_MODE_PARTIAL);
}

inline const lv_font_t *font(int size)
{
    lv_font_t *font = lv_tiny_ttf_create_data(ttf.data(), ttf.size(), size);
    // It has no emoji, and LVGL would log each one as an error
    static const auto glyph_of = font->get_glyph_dsc;
    font->get_glyph_dsc = [](const lv_font_t *font, lv_font_glyph_dsc_t *to, uint32_t letter, uint32_t next) { return letter < 0x10000 && glyph_of(font, to, letter, next < 0x10000 ? next : 0); };
    return font;
}

inline void run(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i += 5) {
        now += 5;
        lv_timer_handler();
    }
}

inline void press(int x, int y)
{
    finger = {x, y};
    down = true;
    run(60);
}

inline void release()
{
    down = false;
    run(80);
}

inline void tap(int x, int y)
{
    press(x, y);
    release();
}

inline void drag(int x, int y, int dx, int dy, int settle = 500)
{
    press(x, y);
    for (int i = 1; i <= 10; i++) {
        finger = {x + dx * i / 10, y + dy * i / 10};
        run(35);        // It is read every 33 ms
    }
    down = false;
    run(static_cast<uint32_t>(settle));
}

inline uint32_t rgb(uint16_t p)
{
    const uint32_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
    return (r * 255 / 31) << 16 | (g * 255 / 63) << 8 | b * 255 / 31;
}

// Red, green and blue of a part of the screen
inline std::vector<uint8_t> colors_of(const lv_area_t &part, bool round_mask, bool threshold)
{
    std::vector<uint8_t> all;
    for (int y = part.y1; y <= part.y2; y++) {
        for (int x = part.x1; x <= part.x2; x++) {
            uint32_t color = rgb(pixels[static_cast<size_t>(y * width + x)]);
            const int dx = 2 * x + 1 - width, dy = 2 * y + 1 - height;
            if (round_mask && dx * dx + dy * dy > width * width) {
                color = 0x50555F;
            } else if (threshold) {
                const uint32_t light = ((color >> 16) * 77 + ((color >> 8) & 255) * 150 + (color & 255) * 29) >> 8;
                color = light > 127 ? 0xFFFFFF : 0;
            }
            all.insert(all.end(), {static_cast<uint8_t>(color >> 16), static_cast<uint8_t>(color >> 8), static_cast<uint8_t>(color)});
        }
    }
    return all;
}

// As a PPM file. sheets.py puts them together.
inline void save(const std::string &path, lv_area_t part, bool round_mask, bool threshold)
{
    part.x1 = LV_MAX(part.x1, 0), part.y1 = LV_MAX(part.y1, 0);
    part.x2 = LV_MIN(part.x2, width - 1), part.y2 = LV_MIN(part.y2, height - 1);
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << (part.x2 - part.x1 + 1) << " " << (part.y2 - part.y1 + 1) << "\n255\n";
    const std::vector<uint8_t> all = colors_of(part, round_mask, threshold);
    out.write(reinterpret_cast<const char *>(all.data()), static_cast<std::streamsize>(all.size()));
}

} // namespace sim
