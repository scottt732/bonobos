#pragma once

#include <vector>
#include "../colour_math.hpp"
#include "../paint.hpp"

// Drawing that the components for colours share. Not for apps
namespace arx {

// What lies along a track: colours at equal distances, or from clear to one colour
struct Band {
    std::vector<uint32_t> colors{};
    bool clear = false;         // From nothing to colors[0]
    bool hues = false;          // Marks instead of a wedge where there are no colours
};
Band hue_band();

// A band that is higher than wide goes from the bottom up. Its values begin where its round end is over.
void paint_band(Painter &p, Box box, const Band &band);
lv_point_t band_point(const Theme &theme, Box box, float share);
float band_share(const Theme &theme, Box box, int x, int y);        // Under a finger, 0 to 1

// What is dragged. One bit has no colours, so there it is empty.
void paint_handle(Painter &p, int x, int y, int radius, uint32_t fill, bool held, int room = LV_COORD_MAX);     // `room`: how far its line can go before the edge of the stage cuts it off
int handle_radius(const Theme &theme, int wide);                    // On something so wide

// Squares of two greys, and the colour over them. `share` is how much of it there is, at the left and the right end.
void paint_over_chequers(Painter &p, Box box, int radius, uint32_t rgb, float from, float to);
uint32_t chequer(bool dark);
int chequer_size(const Theme &theme);

// A colour to look at. One bit writes what it is, if `words`, and has chequers under it if something shows through.
void paint_swatch(Painter &p, Box box, int radius, uint32_t rgba, uint32_t behind, bool words = true);
std::string color_words(uint32_t rgba);                             // With the alpha channel only where it matters

} // namespace arx
