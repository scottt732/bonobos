#pragma once

#include <cstdint>
#include "lvgl.h"

// How everything looks. Three parts that don't know each other:
//   Skin     what it looks like: colours by role, corners, strokes, how boxes, tracks and states are drawn, motion
//   Metrics  what the display and the hand need: sizes, the shape of the screen, touch or dial, animation or not
//   Fonts    given by the app
namespace arx {

// A colour, and what is written on it. Always given together, so that nobody has to guess. When a pair is too close
// to read, painting moves the second one until it isn't: see readable().
struct Role {
    uint32_t color, on;
};

struct Colors {
    Role background;        // Behind everything
    Role surface;           // Cards and lists on it
    Role raised;            // Controls, and what lies on a surface
    Role primary;
    Role success;
    Role warning;
    Role danger;
    uint32_t muted;         // Text of less importance, on background and surface
    uint32_t outline;       // Borders and dividers
    uint32_t focus;         // What the dial is on
};

enum class Surface : uint8_t {
    Flat,           // Filled, nothing else
    Hairline,       // A thin border, no fill
    Paper,          // A thin border and a soft shadow that never moves
    Chunky,         // A thick lower edge, which a press pushes in
    Glow,           // A thin border that shines when it matters
    Ink,            // One bit: black, white and patterns of both
};
enum class Track : uint8_t { Solid, Thin, Segments, Hatched };
enum class Thumb : uint8_t { Round, Ring, Bar, Square };
enum class FocusMark : uint8_t { Ring, Corners, Glow };

// How the states of any control show. No component decides this for itself.
struct States {
    FocusMark focus;            // The dial would press this
    bool held_fills;            // The dial changes this: the mark is thicker, and also filled softly
    uint8_t pressed_mix;        // Percent toward the text's colour under a finger
    uint8_t disabled_opa;       // Percent. 0 draws a pattern over it instead
};

struct Motion {
    uint16_t quick;             // Milliseconds. Presses, switches
    uint16_t normal;            // Values, focus
    uint16_t slow;              // What comes and goes over the screen
    bool springy;
};

struct Skin {
    const char *name;
    Colors colors;
    Surface surface;
    Track track;
    Thumb thumb;
    States states;
    uint8_t control_round;      // Corners of controls: percent of a full pill
    uint8_t card_radius;        // Corners of cards and dialogs, in pixels on a 466 pixel screen
    uint8_t stroke;             // Borders and icons, in pixels on a 466 pixel screen
    uint8_t track_width;        // In pixels on a 466 pixel screen
    uint8_t density;            // Percent. Below 100 is tighter
    bool capitals;              // Small labels in capitals
    Motion motion;

    bool one_bit() const { return surface == Surface::Ink; }
};

// Ours. Write your own by copying one: README.md
Skin graphite();            // Quiet and dark
Skin paper();               // Light and warm, with green ink
Skin hairline();            // Neutral lines, no fills, square corners
Skin bubble();              // Round, bright and springy
Skin ink();                 // One bit: high contrast, no motion. For small OLEDs and electronic paper too
Skin console();             // Amber segments that glow

struct Skins {
    static constexpr int COUNT = 6;
    static Skin at(int index);
    static const char *id(int index);       // The function that makes it: "graphite"
};

enum class Size : uint8_t { Small, Medium, Large };
enum class Input : uint8_t { TouchAndDial, DialOnly };

constexpr int TINY_BELOW = 128;         // Pixels of the shorter side
// Below that nothing follows the scale. A control is a share of the shorter side high, between two ends, and all else is as it is
namespace tiny {
constexpr int ROW_SHARE = 25;           // Percent of the shorter side
constexpr int ROW_LEAST = 12, ROW_MOST = 20;
constexpr int CONTROL[] = {-2, 0, 6};   // Small, medium and large: so much more than a row
constexpr int ICON[] = {9, 11, 16};
constexpr int GAP = 3, PAD = 4, THUMB = 9, WORDS_GAP = 4, TRACK = 5;
constexpr int BESIDE_COLUMN = 4;        // At each side of a column, unless the screen is round
constexpr int TEXT = 8;                 // One font of about this size for everything
constexpr int CAPITALS = 7;             // What counts of it: how high its capitals are. Another font is as large as makes them so
} // namespace tiny

// What a dial is, and whether it can only be turned: Metrics::dial_turns_only. For who knows what it runs on
struct DialKind {
    const char *name;
    bool turns_only;
};
constexpr DialKind DIAL_KINDS[] = {{"knob", false}, {"knob_without_a_switch", true}, {"crown", true}, {"bezel", true}, {"crown_or_bezel", true}, {"wheel_of_a_mouse", false}, {"arrow_keys", false}, {"none", false}};
constexpr float ROUND_COLUMN = 0.76f;   // How much of a round screen a column gets

struct Metrics {
    int16_t width, height;
    bool round;                         // The display is a circle
    Input input;                        // Without touch, controls can be as small as is readable
    bool animate;                       // Off for slow displays, or for a person who doesn't want it
    int16_t inset_top, inset_bottom;    // What the system draws over at the edges, such as a status bar
    float scale;                        // 1 on a 466 pixel screen
    int16_t control[3];                 // Height of controls, by Size
    int16_t icon[3];
    int16_t gap;                        // Between things that belong together
    int16_t pad;                        // Inside cards
    int16_t thumb;                      // Across
    bool tiny;                          // Such as an OLED of 128 x 64: less around things, and fewer words
    bool dial_turns_only;               // The dial can't be pressed: a tap beside all controls presses what has the focus. Off
    bool no_dial;                       // There is nothing to turn here, as on a phone: no mark shows after a finger, and nothing waits for a dial. Keys have their mark all the same, from the first one on. Off

    static Metrics of(int width, int height, bool round);
    // The same screen without anything to turn. A tiny one is touched then, as nothing else is left
    Metrics without_dial() const;
    // A stage that is a part of this screen, such as one control in a page of something else, and no small screen: it has the sizes of the screen, and only its own width and height
    Metrics part(int width, int height) const;
    int px(float at_466) const;         // Never 0 for something that is there

    // The mask of the screen: the first and the width of the pixels in this row that can be seen
    int row_start(int y) const { return (width - free_width(y, y)) / 2; }
    // The width that can be seen in all rows between these two
    int free_width(int top, int bottom) const;
    // How wide a column can be so that its rows are whole over most of the screen
    int column() const;
};

// A font, and what is needed to put its capitals exactly in the middle
struct Face {
    const lv_font_t *font = nullptr;
    int16_t cap = 0;        // Height of capitals
    int16_t ascent = 0;     // From the top of a line to its baseline
    int16_t line = 0;       // From baseline to baseline in a paragraph

    Face() = default;
    Face(const lv_font_t *font);
};

struct Fonts {
    Face small, text, title, display;
    Face mono;                  // One whose letters are all equally wide, for code. May be left out: fonts.mono = Face(&lv_font_unscii_16)
    Fonts() = default;
    // display is for large numbers, and may be left out
    Fonts(const lv_font_t *small, const lv_font_t *text, const lv_font_t *title, const lv_font_t *display = nullptr);
};

// What the four are meant to be on a 466 pixel screen, by Fonts: small, text, title, display. An app gives fonts of about these
constexpr int TEXT_SIZES[] = {20, 26, 34, 64};

// What happens to text that is too long. Labels have one line, details and messages may have more.
struct TextRules {
    enum class Cut : uint8_t { Dots, Clip } cut = Cut::Dots;
    uint8_t detail_lines = 2;
    uint8_t message_lines = 6;
};

enum class Variant : uint8_t { Solid, Soft, Outline, Ghost };
enum class Tone : uint8_t { Primary, Neutral, Success, Warning, Danger };

struct Theme {
    Skin skin;
    Metrics metrics;
    Fonts fonts;
    TextRules text;

    const Colors &colors() const { return skin.colors; }
    int px(float at_466) const { return metrics.px(at_466); }
    int control(Size size) const { return metrics.control[static_cast<int>(size)] * skin.density / 100; }
    int icon(Size size) const { return metrics.icon[static_cast<int>(size)]; }
    int stroke() const { return px(skin.stroke); }
    int card_radius() const { return metrics.tiny ? (skin.card_radius ? 2 : 0) : px(skin.card_radius); }
    int control_radius(int height) const { return height * skin.control_round / 200; }
    int words_gap() const { return metrics.tiny ? tiny::WORDS_GAP : px(14); }                         // Between a control and its words
    const Face &body() const { return metrics.tiny ? fonts.small : fonts.text; }
    int track_width() const { return metrics.tiny ? tiny::TRACK : px(skin.track_width); }
    Role tone(Tone tone) const;
    // 0 when nothing should move
    uint32_t quick() const { return metrics.animate ? skin.motion.quick : 0; }
    uint32_t normal() const { return metrics.animate ? skin.motion.normal : 0; }
    uint32_t slow() const { return metrics.animate ? skin.motion.slow : 0; }
};

uint32_t mix(uint32_t a, uint32_t b, int percent_of_b);
// WCAG's measure, from 1 to 21. Text needs 4.5.
float contrast(uint32_t a, uint32_t b);
// `color`, moved toward black or white until it can be read on `behind`
uint32_t readable(uint32_t color, uint32_t behind, float at_least = 4.5f);
// The first pair of a skin that is hard to read, or nullptr. For the tests of your own skins.
const char *hard_to_read(const Skin &skin);

} // namespace arx
