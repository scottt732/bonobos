#pragma once

#include <cstdint>

// Icons as strokes on a grid of 24 x 24, drawn with the skin's stroke at any size. An app has only those it names.
namespace arx {

struct Icon {
    // Points x, y joined by lines. UP ends a line. ARC cx, cy, r, from, to (in steps of 15 degrees, clockwise from
    // the top) and DOT cx, cy, r stand between lines. WIDE makes the lines after it wide enough to fill a shape.
    const int8_t *strokes;
    uint8_t length;
};

namespace icons {
constexpr int8_t UP = 100, ARC = 101, DOT = 102, WIDE = 103;
constexpr int GRID = 24, WIDE_ON_GRID = 4;      // How wide those lines are

extern const Icon play, pause, stop, next, previous, plus, minus, check, cross, chevron_right, chevron_left, chevron_down,
    chevron_up, arrow_left, arrow_right, menu, more, search, heart, star, sun, moon, bulb, lock, bell, mic, speaker, mute, clock, calendar, wifi,
    battery, drop, flame, home, person, music, settings, trash, info, warning, power, refresh, grid, edit, share, backspace,
    repeat, shuffle, snow, eye, bolt, record, metronome, split, several;
} // namespace icons

} // namespace arx
