#pragma once

#include <string>
#include <vector>
#include "icons.hpp"
#include "text.hpp"
#include "theme.hpp"

// Drawing with a theme. Every component goes through this, so a skin only has to be understood here.
namespace kit {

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
// How far the mark of the focused control goes beyond it
int focus_reach(const Theme &theme);
// The lower edge of the Chunky surface
int edge_height(const Theme &theme);

class Painter {
public:
    Painter(lv_layer_t *layer, const Theme &theme, const lv_area_t &area) : theme(theme), _layer(layer), _x(area.x1), _y(area.y1) {}

    const Theme &theme;
    int opa = 100;              // Percent, for everything drawn from now on

    // Plain shapes. Angles are degrees clockwise from the top.
    void rect(Box box, int radius, uint32_t color, int percent = 100);
    void frame(Box box, int radius, uint32_t color, int width, int percent = 100);
    void disc(int cx, int cy, int radius, uint32_t color, int percent = 100);
    void circle(int cx, int cy, int radius, int width, uint32_t color);
    void arc(int cx, int cy, int radius, int width, float from, float to, uint32_t color, bool round_ends);
    void line(int x0, int y0, int x1, int y1, int width, uint32_t color, bool round_ends = true);
    void fade(Box box, uint32_t color, Side from);          // From the colour at this side to nothing

    // One line, its capitals in the middle of the box, cut if it is too long
    void text(const Face &face, const std::string &text, Box box, Align align, uint32_t color);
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
    lv_opa_t strength(int percent) const { return static_cast<lv_opa_t>(255 * opa / 100 * percent / 100); }

    lv_layer_t *_layer;
    int _x, _y;
};

// Where a point on a circle is
int circle_x(int cx, float radius, float degrees);
int circle_y(int cy, float radius, float degrees);
// What has to be drawn again when this part of an arc changed
Box arc_box(int cx, int cy, int radius, float from, float to, int margin);

} // namespace kit
