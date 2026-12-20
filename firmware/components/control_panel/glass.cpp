#include "glass.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <new>

#include "esp_log.h"
#include "esp_timer.h"

namespace glass {

static constexpr int CELL = 8;              // Pixels that become one before blurring
static constexpr int RADIUS = 2, PASSES = 2;        // In cells
static constexpr int TINT[3] = {14, 16, 22};        // Red, green, blue
static constexpr int TINT_PART = 115;       // Of 256: enough for white text on a white page

struct Color {
    uint16_t part[3];                       // 8 bits each, with room to add
};

static void blur(Color *cells, int width, int height, int step_x, int step_y)
{
    const int length = step_x ? width : height, lines = step_x ? height : width;
    Color line[128];
    for (int l = 0; l < lines; l++) {
        Color *start = cells + (step_x ? l * width : l);
        const int step = step_x ? 1 : width;
        for (int i = 0; i < length; i++) {
            for (int p = 0; p < 3; p++) {
                int sum = 0;
                for (int d = -RADIUS; d <= RADIUS; d++) {
                    sum += start[std::clamp(i + d, 0, length - 1) * step].part[p];
                }
                line[i].part[p] = sum / (2 * RADIUS + 1);
            }
        }
        for (int i = 0; i < length; i++) {
            start[i * step] = line[i];
        }
    }
}

lv_draw_buf_t *take(lv_obj_t *screen)
{
    const int64_t started = esp_timer_get_time();
    lv_draw_buf_t *picture = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB565);
    if (!picture) {
        return nullptr;
    }
    const int width = picture->header.w, height = picture->header.h;
    const int stride = picture->header.stride / 2;
    const int columns = (width + CELL - 1) / CELL, rows = (height + CELL - 1) / CELL;
    const std::unique_ptr<Color[]> cells(new (std::nothrow) Color[columns * rows]);
    if (!cells || columns > 128 || rows > 128) {
        free(picture);
        return nullptr;
    }
    uint16_t *pixels = reinterpret_cast<uint16_t *>(picture->data);
    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < columns; column++) {
            int sum[3] = {}, count = 0;
            for (int y = row * CELL; y < std::min((row + 1) * CELL, height); y += 2) {
                for (int x = column * CELL; x < std::min((column + 1) * CELL, width); x += 2) {
                    const uint16_t pixel = pixels[y * stride + x];
                    sum[0] += (pixel >> 11) << 3;
                    sum[1] += (pixel >> 5 & 63) << 2;
                    sum[2] += (pixel & 31) << 3;
                    count++;
                }
            }
            for (int p = 0; p < 3; p++) {
                cells[row * columns + column].part[p] = (sum[p] / count * (256 - TINT_PART) + TINT[p] * TINT_PART) / 256;
            }
        }
    }
    for (int pass = 0; pass < PASSES; pass++) {
        blur(cells.get(), columns, rows, 1, 0);
        blur(cells.get(), columns, rows, 0, 1);
    }

    // Back to full size, between the middles of the cells. 16 bits show steps in soft colors, so dither.
    static constexpr uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = 0; y < height; y++) {
        const int at_y = std::clamp(y * 2 + 1 - CELL, 0, (rows - 1) * CELL * 2);
        const int row = at_y / (CELL * 2), low = at_y % (CELL * 2), next_row = std::min(row + 1, rows - 1);
        for (int x = 0; x < width; x++) {
            const int at_x = std::clamp(x * 2 + 1 - CELL, 0, (columns - 1) * CELL * 2);
            const int column = at_x / (CELL * 2), right = at_x % (CELL * 2);
            const int next = std::min(column + 1, columns - 1);
            const Color &a = cells[row * columns + column], &b = cells[row * columns + next];
            const Color &c = cells[next_row * columns + column], &d = cells[next_row * columns + next];
            int color[3];
            for (int p = 0; p < 3; p++) {
                color[p] = ((a.part[p] * (2 * CELL - right) + b.part[p] * right) * (2 * CELL - low) +
                            (c.part[p] * (2 * CELL - right) + d.part[p] * right) * low) / (4 * CELL * CELL);
            }
            const int noise = DITHER[y & 3][x & 3];
            const int red = std::min(color[0] + noise / 2, 255) >> 3;
            const int green = std::min(color[1] + noise / 4, 255) >> 2;
            const int blue = std::min(color[2] + noise / 2, 255) >> 3;
            pixels[y * stride + x] = red << 11 | green << 5 | blue;
        }
    }
    lv_draw_buf_flush_cache(picture, nullptr);
    ESP_LOGI("glass", "Took %d ms", static_cast<int>((esp_timer_get_time() - started) / 1000));
    return picture;
}

void free(lv_draw_buf_t *picture)
{
    if (picture) {
        lv_draw_buf_destroy(picture);
    }
}

} // namespace glass
