#pragma once

#include <cstdint>
#include <vector>

// Numbers after each other: what a chart needs to know about them
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit. What isn't a number is a hole: nobody knew the value then. It is in no scale, and no line goes through it
namespace series {

struct Summary {
    int count = 0;                      // Of those that somebody knew
    float low = 0, high = 0, last = 0;  // `last` is the last one that somebody knew
    int holes = 0;
    bool ends_in_a_hole = false;        // So nobody knows it now
};
Summary summary_of(const std::vector<float> &values);

struct Scale {
    float low = 0, high = 1;        // Its ends
    float step = 1;                 // Between two of its lines. 1, 2 or 5 times a power of ten
};
// Round ends around all of the values, with at most so many steps between them, and never less than two allowed. `from_zero`: 0 is on it, as bars need. Values that are all
// the same have a step below and one above them
Scale scale_of(const std::vector<float> &values, bool from_zero, int most = 4);

float share_of(float value, float low, float high);     // Where it is between the two, from 0 to 1. Beyond an end is the end
int nearest(float share, int count);                    // Of so many points at equal distances, the first at 0 and the last at 1

// From where to where a line goes that fills its height. With the values' own smallest step, as somebody said it, that is never less than ten of these, around the middle of what is known: 21.0 to 21.1 in steps of 0.1 is
// nearly flat, and 15 to 25 isn't. Without a step (0 or less) it is as the values are
struct Span {
    float low = 0, high = 0;
};
constexpr int LEAST_STEPS = 10;
Span span_of(const std::vector<float> &values, float least_step);

// What a line is drawn through, from one hole to the next: the numbers of the first and the last value. One alone is a dot
struct Piece {
    int from = 0, to = 0;
};
std::vector<Piece> pieces_of(const std::vector<float> &values);
// The number of the first value that is drawn where there is room for so many pixels and each has so many of its own. The newest that fit: none are left out in between, and none become one
int newest(int count, int room, int each);

// How the lines of one chart are told apart without their colours, in their order. After the last of them it begins again
enum class Dot : uint8_t { Disc, Square, Triangle, Ring };
struct Stroke {
    int lengths[4];                     // So much line, so much of nothing, and so on, in pixels on a 466 pixel screen. All 0: without a break
    int tiny[4];                        // On a tiny one
    Dot dot;                            // Where one of its points stands alone, and on the point that the chart is on
};
constexpr int STROKES = 4;
constexpr Stroke STROKES_OF[STROKES] = {{{0, 0, 0, 0}, {0, 0, 0, 0}, Dot::Disc}, {{16, 10, 16, 10}, {4, 2, 4, 2}, Dot::Square}, {{2, 9, 2, 9}, {1, 2, 1, 2}, Dot::Triangle}, {{18, 8, 2, 8}, {5, 2, 1, 2}, Dot::Ring}};

} // namespace series

} // namespace arx
