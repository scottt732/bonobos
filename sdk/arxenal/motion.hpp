#pragma once

#include <cstdint>
#include <optional>

// How something lies and where it points, from what an accelerometer and a magnetometer say
namespace arx {

struct Three {
    float x = 0, y = 0, z = 0;
};

// This needs only the standard library, not LVGL or the rest of the kit. All angles are in degrees.
// Axes as aircraft and phones have them: x goes forward, or to the upper edge of a screen, y to the right, and z down, out of its back. Lying still and flat an
// accelerometer says 1 g on z. One that is mounted another way, or says the opposite, has to be turned to that first
namespace motion {

struct Tilt {
    float pitch = 0;            // Its front, or its upper edge, is so much higher. From -90 to 90
    float roll = 0;             // Its right side is so much lower. From -180 to 180
};
// From gravity, in any unit: Freescale AN4248, equations 13 and 15. Right only while nothing else moves it. Nothing if there is no gravity at all
std::optional<Tilt> tilt_of(const Three &gravity);
// How far it is from lying flat, whichever way
float off_level(const Tilt &tilt);
// Where its front points, from 0 to 360 clockwise from magnetic north, however it is tilted: Freescale AN4248, equation 22. Nothing near a magnetic pole, or
// without a field. The magnet's own offset (hard iron) has to be taken away before
std::optional<float> heading(const Three &gravity, const Three &field);

float around(float degrees);                    // From 0 to 360, without 360 itself
float turn(float from, float to);               // The shorter way: from -180 to 180, to the right if it is more than 0. The opposite is 180
// Which of the 4, 8 or 16 points of the compass is nearest, by its number among the 16: 0 is north, 4 east. From the middle between two to the next one
int point_of(float degrees, int points = 8);
float magnitude(const Three &of);

// What an artificial horizon shows. Sky, ground, the edge between them and the lines of pitch are one picture: it is moved down as the front rises, and turned the other
// way than what it is on: to the left as that rolls to the right. So its lines are parallel to the edge, and rolled to the right by less than 90 degrees the right
// end of all of them is the higher one. Places are from the middle of the face, in shares of its radius: x to the right, y down
class Horizon {
public:
    static constexpr float TO_THE_EDGE = 40;    // So many degrees of pitch are as far as its radius
    Horizon(float pitch, float roll);
    float below(float x, float y) const;        // How far this place is below the edge. More than 0 is ground, and less is sky
    struct Place {
        float x, y;
    };
    // A place on the line for so many degrees of pitch, so far along it from its middle. 0 is the edge itself
    Place on_line(float degrees, float along) const;
    int higher_end() const;                     // Of the edge and of all lines: 1 is the right one, -1 the left one, 0 neither, as it lies flat or stands upright
    std::optional<float> crosses() const;       // Where the edge is, straight above or below the middle. Nothing if it stands upright

private:
    double _pitch, _across, _down;
};

// Words that are too long for their place and go by. How far they have gone to the left, so many milliseconds after they were first there: they rest, go on until the same words, which follow after a gap, are where
// they began, and begin again. `words`, `gap` and what comes of it are pixels, and `each` is pixels in a second
constexpr int MARQUEE_REST = 2000;
int gone_by(int64_t after, int words, int gap, int each);

} // namespace motion

} // namespace arx
