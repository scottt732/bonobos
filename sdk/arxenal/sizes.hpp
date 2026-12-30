#pragma once

#include "theme.hpp"

// How large the parts of components are that Metrics doesn't have. Once, so that the catalogue and what is drawn can't differ
namespace arx {

struct Measure {
    int16_t at_466;             // On a screen of 466 pixels. Others scale it by their shorter side
    int16_t tiny;               // On any tiny one, where it doesn't follow that
    bool of_text = false;       // There it is so much more than the capitals of its text are high
    int of(const Theme &theme) const { return !theme.metrics.tiny ? theme.px(at_466) : tiny + (of_text ? theme.fonts.small.cap : 0); }
};

namespace sizes {

// Buttons and switches
constexpr Measure SWITCH_WIDTH = {76, 17}, SWITCH_HEIGHT = {42, 9};
constexpr Measure MARK = {30, 9};                   // The box of a checkbox and the circle of a radio button
// Values
constexpr Measure HEAD = {42, 4, true};                  // A label over a track, with the value across from it
constexpr Measure FADER = {240, 40}, CAP_WIDTH = {56, 11}, CAP_HEIGHT = {28, 5};        // How far a fader goes, and what it is held by
constexpr Measure CELL = {84, 17}, GRID_CELL = {64, 9}, CELL_GAP = {8, 1};      // A lit pad, and one of a grid at most
constexpr Measure RATING = {56, 13};                // Each star, with what is around it
// Codes, times, colours, days
constexpr Measure KEYPAD_KEY = {68, 11}, KEYPAD_GAP = {10, 2}, KEYPAD_HEAD = {66, 9};
constexpr Measure DAY_WIDTH = {47, 17}, DAY_HEIGHT = {41, 9}, MONTH_HEAD = {46, 9}, WEEKDAYS = {28, 0};
// Fields
constexpr Measure FIELD_HEAD = {38, 4, true};            // The label over the box, and what is said across from it
constexpr Measure FIELD_PAD = {8, 0};               // Inside the box, at both ends
constexpr Measure FIELD_ROW = {42, 4, true};             // A row of parts, or more if the letters need it
constexpr Measure FIELD_MORE = {14, 0};             // What the box is higher than its rows
constexpr Measure FIELD_DOT = {10, 3};              // Not sent yet
constexpr Measure PART_PAD = {4, 0};                // Beside a part, unless it says something else
constexpr Measure NOW_LINE = {30, 3, true};              // Under a control: what it is elsewhere
// Tracks and swatches
constexpr Measure TRACK_HEIGHT = {26, 7}, TRACK_ROW = {52, 11}, TRACK_HANDLE = {13, 2}, TRACK_SIDE = {12, 4};
constexpr Measure SWATCH = {48, 12}, SWATCH_GAP = {12, 2};
// Keys
constexpr Measure KEY_HEIGHT = {54, 10}, KEY_HEIGHT_ROUND = {46, 10}, KEY_GAP = {5, 1};
constexpr Measure KEYS_WIDTH = {640, 0}, KEYS_WIDTH_ROUND = {392, 0};   // At most. A tiny screen gives them all of its width but 2 pixels
constexpr Measure TYPED_LINE = {50, 13}, TYPED_HEAD = {28, 0};          // The text over the keys, and what it is for

// Charts and meters
constexpr Measure CHART = {150, 26};                // Its picture, unless it is given a height
constexpr Measure METER = {18, 5}, STEPS_TRACK = {12, 4}, STEPS_GAP = {6, 2};
constexpr Measure RANGE_TRACK = {10, 3}, RANGE_THUMB = {24, 7};
// More
constexpr Measure LOG_PAD = {16, 2};                // Inside a log and a block of code
constexpr Measure GRADIENT = {26, 5}, GRADIENT_HANDLE = {17, 4};
// What sensors say
constexpr Measure FACE = {240, 46};                 // Across: compass, attitude, barometer, wind, clock, a round level
constexpr Measure VIAL_WIDTH = {300, 60}, VIAL_HEIGHT = {60, 13};
constexpr Measure ZONES = {38, 9}, ZONES_LINE = {12, 3}, ZONES_VALUE = {26, 7};       // The room for a scale in zones, its line, and what stands on it
constexpr Measure AXIS_ROW = {40, 11}, BATTERY = {56, 11}, VESSEL = {170, 40}, DISTANCE = {46, 11};
// Shares, a pad, and the places of an app
constexpr Measure DONUT = {200, 46}, USAGE_BAR = {30, 9}, STATUS_DOT = {14, 5};
constexpr Measure PAD = {240, 44}, ORDER_ROW = {54, 5, true}, BOTTOM_BAR = {76, 13}, DRAWER_ROW = {62, 14};

// Music
constexpr Measure KEYS_HEIGHT = {170, 34}, STEP = {30, 7}, ROLL = {230, 40}, CLIP = {52, 11}, STRIP = {96, 24}, STRIP_SWITCH = {30, 9}, STRIP_PAN = {84, 21}, STEREO = {14, 4};
constexpr Measure ROLL_LANE = {60, 11}, ROLL_TOOLS = {48, 11};
constexpr Measure KEYBED = {200, 38}, SURFACE = {300, 50};
constexpr Measure SCALE_KEYS = {44, 10}, TRANSPORT_LINE = {54, 4, true};

// Cards
constexpr Measure CARD = {110, 21};

} // namespace sizes

} // namespace arx
