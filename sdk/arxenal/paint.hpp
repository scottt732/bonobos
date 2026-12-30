#pragma once

#include <string>
#include <vector>
#include "numbers.hpp"
#include "icons.hpp"
#include "text.hpp"
#include "theme.hpp"

// Drawing with a theme. Every component goes through this, so a skin only has to be understood here.
namespace arx {

// A rectangle in the coordinates of a component: 0, 0 is its top left corner
struct Box {
    int x = 0, y = 0, w = 0, h = 0;

    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    Box inset(int by) const { return {x + by, y + by, w - 2 * by, h - 2 * by}; }
    Box inset(int sides, int ends) const { return {x + sides, y + ends, w - 2 * sides, h - 2 * ends}; }
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// What a control is in right now. A skin says how each looks.
enum State : uint8_t { FOCUSED = 1, HELD = 2, PRESSED = 4, DISABLED = 8, ON = 16, LOADING = 32, ERROR = 64 };

enum class Side : uint8_t { Top, Bottom, Left, Right };
enum class Align : uint8_t { Left, Center, Right };

// How one box looks, after the skin, the variant, the tone and the state were taken into account
struct Look {
    uint32_t fill = 0;
    uint32_t ink = 0;           // Text and icons on it
    uint32_t line = 0;
    bool filled = false;
    bool pushed = false;
    bool shines = false;
    bool deep = false;          // Has the skin's edge or shadow
    uint8_t border = 0;
};

Look control_look(const Theme &theme, Variant variant, Tone tone, uint8_t state, uint32_t behind);
Look card_look(const Theme &theme, uint32_t behind);
// Those of components that mix their own. Here, so that the catalogue has them for others: skins.json
Look list_window_look(const Theme &theme, uint32_t behind);         // Around what a press picks
struct RowColors {
    uint32_t text, danger, detail, mark;            // `mark` says that it is chosen
    uint32_t ground;                                // What they are on
};
RowColors list_colors(const Theme &theme, uint32_t behind, bool inside);     // Inside the window, or beside it
uint32_t list_icon(const Theme &theme, Tone tone, uint32_t behind, bool inside);
Look alert_look(const Theme &theme, Tone tone, uint32_t behind);
Look avatar_look(const Theme &theme, Tone tone, uint32_t behind);
Look art_look(const Theme &theme, uint32_t behind);                 // In place of a picture of what is playing
Look toast_look(const Theme &theme);                                // It is over everything, whatever that is
Look hint_look(const Theme &theme);
Look switch_look(const Theme &theme, bool on);                      // Its track, and as ink what moves on it
uint32_t alert_text(const Theme &theme, const Look &look);          // Below its title
uint32_t tone_color(const Theme &theme, Tone tone);                 // That of marks: neutral is what matters less
uint32_t dividing_line(const Theme &theme, uint32_t behind);        // Between rows, and under tabs
uint32_t lightly_pressed(const Theme &theme, uint32_t behind);      // One of several in a row of its own
uint32_t row_pressed(const Theme &theme, uint32_t behind);
uint32_t card_pressed(const Theme &theme, const Look &card);         // What it is filled with then
uint32_t position_handle(const Theme &theme);                        // On the ring of what is playing
uint32_t past_bar(const Theme &theme, Tone tone, uint32_t behind);  // Of a sparkline, all but the last
uint32_t area_color(const Theme &theme, Tone tone, uint32_t behind);          // Below the line of a chart
// Of what sensors say, and of shares
uint32_t level_fill(const Theme &theme, Tone tone, uint32_t behind);          // What the bubble of a level moves on: success while it is level, and else primary
struct HorizonColors {
    uint32_t sky, ground;
    uint32_t on_sky, on_ground;                     // The lines of pitch on each
    uint32_t wings;                                 // What it is on, which stays in the middle
};
HorizonColors horizon_colors(const Theme &theme, uint32_t behind);
uint32_t near_area(const Theme &theme, uint32_t behind);            // What counts as near before a sensor for distance. With one bit there is none, but a line at its end
constexpr int SHARE_COLORS = 10;
uint32_t share_color(const Theme &theme, int index, uint32_t behind);         // Of a donut and a usage bar, in order: five tones, and the same ones paler
// Of a panel
struct CapLook {                    // What a fader is held by
    uint32_t fill, edge, line;      // `line` runs across its middle
    bool wide;                      // Its edge is as thick as that of a ring
};
CapLook cap_look(const Theme &theme, uint32_t color, uint32_t behind);          // By the colour of the fader, and with an edge that is seen on what it is on
Look knob_look(const Theme &theme, uint32_t behind);            // In the ring of an endless dial. Its ink is the notch
struct CellColors {                 // Of a lit pad
    uint32_t fill, line;            // `fill` is its light. Off, it has none
    uint32_t bar, rest;             // How much, and what is left of it
    uint32_t ink;                   // Its label
};
CellColors cell_colors(const Theme &theme, uint32_t color, bool on, float amount, uint32_t behind);        // `amount` from 0 to 1, whichever way
uint32_t cell_ring(const Theme &theme, uint32_t fill);              // Inside its edge while it is held: seen on its light, whatever colour that has
struct KeyColors {                  // Of a piano. The lighter and the darker of what the skin writes with and on, so that a white key is white in every skin
    uint32_t white, black, line;
    uint32_t down;                  // A key that sounds, or is held
    uint32_t mark_white, mark_black;    // The dot of one that is in the scale
    uint32_t ink_white, ink_down;   // Its name
    uint32_t gone_white, gone_black;    // One beyond the notes that there are
};
KeyColors key_colors(const Theme &theme, uint32_t behind);
struct CardColors {                 // Of playing cards. The face is the lightest that the skin has, and the suits are told by their shape as well
    uint32_t face, line;            // `line` is its edge
    uint32_t black, red;
    uint32_t back, back_mark;
    uint32_t place;                 // The edge of a place without a card
};
CardColors card_colors(const Theme &theme, uint32_t behind);
uint32_t learning_color(const Theme &theme, uint32_t behind);           // Around what waits to be given a control
uint32_t no_further(uint32_t ink, const Theme &theme, uint32_t ground);     // A plus at the end of the range
uint32_t picker_line(const Theme &theme, uint32_t behind);          // Around the colour in the middle of a ring
uint32_t lower_edge(uint32_t fill);                                 // Of the Chunky surface
struct Shade {                      // What a box throws on what is behind it, in pixels on a 466 pixel screen
    uint32_t color;
    int percent, width, down;       // 0 percent: nothing
    bool own;                       // In the colour of the box itself, and only of one that shines
};
Shade shade_of(const Skin &skin);
struct Glow {                       // What the focus mark throws around itself, in pixels on a 466 pixel screen
    uint32_t color;
    int percent, width;             // 0 percent: nothing
    int line;                       // How wide the mark itself is then
};
Glow glow_of(const Skin &skin, bool held);
struct ThumbShade {                 // Under what is dragged on a track, as large as that
    uint32_t color;
    int percent, down;
};
ThumbShade thumb_shade(const Skin &skin);
struct Shine {                      // Over the line under the chosen tab: a band of its colour that can be seen through
    int percent, height;            // So much higher than the line
};
Shine tab_shine(const Skin &skin);
constexpr int WHEEL_FARTHEST = 50;                                  // Percent of its colour that a row at the edge of a wheel has
int wheel_strength(const Theme &theme, float share);                // By how far a row is from the middle to the edge
Look wheel_window_look(const Theme &theme, uint32_t behind);        // Around what is chosen. Its lines are above and below only
uint32_t wheel_row(const Theme &theme, uint32_t behind, float share);       // One beside the window
constexpr int SWELLS = 12;
uint32_t skeleton_color(const Theme &theme, int swell);             // `swell`: from 0 to SWELLS and back
struct Scrim {
    uint32_t color;
    int percent;
};
Scrim scrim(const Theme &theme);                                    // Over what is behind something open
int list_strength(const Theme &theme, float share);                 // Percent of a row's colours, by how far it is from the middle to the edge
// How far the mark of the focused control goes beyond it
int focus_reach(const Theme &theme);
int focus_room(const Theme &theme, bool held);          // How much of that its line takes, with the gap before it
// The lower edge of the Chunky surface
int edge_height(const Theme &theme);

class Painter {
public:
    Painter(lv_layer_t *layer, const Theme &theme, const lv_area_t &area) : theme(theme), _layer(layer), _x(area.x1), _y(area.y1) {}

    const Theme &theme;
    int opa = 100;              // Percent, for everything drawn from now on

    // Whether something in there would be seen. A screen is drawn in parts, and each asks for all of it. LVGL keeps also what lies outside of the part and looks through it for each thing that it
    // draws, so with many shapes that takes most of the time. What is drawn here is left out by itself. A component can ask before it works out many of them
    bool shows(Box box) const { return meets(place(box)); }

    // Plain shapes. Angles are degrees clockwise from the top.
    void rect(Box box, int radius, uint32_t color, int percent = 100);
    void frame(Box box, int radius, uint32_t color, int width, int percent = 100);
    void dashes(Box box, uint32_t color, int width);        // A frame of short lines, just inside of the box
    void disc(int cx, int cy, int radius, uint32_t color, int percent = 100);
    void circle(int cx, int cy, int radius, int width, uint32_t color);
    void arc(int cx, int cy, int radius, int width, float from, float to, uint32_t color, bool round_ends);
    void line(int x0, int y0, int x1, int y1, int width, uint32_t color, bool round_ends = true);
    void triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color);      // Filled
    void fade(Box box, uint32_t color, Side from);          // From the colour at this side to nothing
    void blend(Box box, uint32_t from, uint32_t to, bool upright);      // From left to right, or from the bottom up

    // One line, its capitals in the middle of the box, cut if it is too long
    void text(const Face &face, const std::string &text, Box box, Align align, uint32_t color);
    // A few letters around their middle, turned by so many degrees. Each is drawn as a picture of its own, so it isn't for long texts
    void turned_text(const Face &face, const std::string &text, float cx, float cy, float degrees, uint32_t color);
    // Lines from wrap_text(), from the top of the box
    void lines(const Face &face, const std::vector<std::string> &lines, Box box, Align align, uint32_t color);
    // Scaled to fill the box, from its middle. The picture has to stay where it is.
    void picture(const lv_image_dsc_t &picture, Box box, int radius);
    void icon(const Icon &icon, int cx, int cy, int size, uint32_t color, float weight = 1);

    // Skinned parts
    Box box(Box box, int radius, const Look &look);         // Returns where the content goes: a pushed box moves
    void track(Box box, float from, float to, uint32_t color);      // Fractions. Vertical, from the bottom, if higher than wide
    void arc_track(int cx, int cy, int radius, int width, float start, float sweep, float from, float to, uint32_t color);
    void thumb(int cx, int cy, int size, uint32_t color, bool upright = true);
    void spinner(int cx, int cy, int radius, uint32_t color, float turn);
    void focus(Box box, int radius, bool held);
    void veil(Box box);         // For disabled things on one-bit displays

private:
    lv_area_t place(Box box) const;
    bool meets(const lv_area_t &area) const
    {
        const lv_area_t &part = _layer->_clip_area;
        return area.x1 <= part.x2 && area.x2 >= part.x1 && area.y1 <= part.y2 && area.y2 >= part.y1;
    }
    lv_opa_t strength(int percent) const { return static_cast<lv_opa_t>(255 * opa / 100 * percent / 100); }

    lv_layer_t *_layer;
    int _x, _y;
};

// Where a point on a circle is
int circle_x(int cx, float radius, float degrees);
int circle_y(int cy, float radius, float degrees);
// What has to be drawn again when this part of an arc changed
Box arc_box(int cx, int cy, int radius, float from, float to, int margin);

} // namespace arx
