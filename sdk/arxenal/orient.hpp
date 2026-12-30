#pragma once

#include "motion.hpp"
#include "sensed.hpp"

// How something lies, and where it points. motion.hpp makes these angles of what an accelerometer and a magnetometer say
namespace arx {

struct LevelOptions {
    std::string label{};
    std::string id{};                           // "level" without a label
    Maybe x{}, y{};              // Degrees: how much higher its right side is, and its upper one. The bubble goes there
    bool two_axes = false;                      // A round one for both. Otherwise only x counts
    float within = 0.5f;                        // So many degrees still count as level
    float range = 10;                           // Where the bubble is at the edge
    float step = 0.1f;
    int size = 0;                               // Across. 0: 240 pixels on a 466 pixel screen, and 300 with one axis
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_zero{};            // It lies flat now, whatever it says: offered as <id>-zero
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A spirit level, for one axis or for two
class Level final : public Faced {
public:
    Level(lv_obj_t *parent, LevelOptions options);
    void set(Maybe x, Maybe y = {});
    bool known() const { return _options.x && (!_options.two_axes || _options.y); }
    bool is_level() const;
    const char *id_endings() const override { return "-zero"; }

protected:
    Extent face(int width) const override;
    void paint_face(Painter &p, Box box) override;
    std::string says() const override;
    std::string caption() const override;       // One line for each side
    uint32_t caption_color() const override { return is_level() ? color_of(Tone::Success, 4.5f) : known() ? ink() : muted(); }

private:
    std::vector<std::string> sides() const;
    float at(const Maybe &value) const { return value ? measures::rounded(*value, _options.step) : 0; }
    LevelOptions _options;
    MaybeTween _x, _y;
};
Ref<Level> level(lv_obj_t *parent, LevelOptions options);

struct AttitudeOptions {
    std::string label{};
    Maybe pitch{}, roll{};       // Degrees: its front is so much higher, and its right side so much lower
    float step = 1;
    int size = 0;
    int width = FILL;
    std::optional<int> age{};
};

// An artificial horizon: what it is on stays, and the sky and the ground move behind that
class Attitude final : public Faced {
public:
    Attitude(lv_obj_t *parent, AttitudeOptions options);
    void set(Maybe pitch, Maybe roll);
    bool known() const { return _options.pitch && _options.roll; }

protected:
    void paint_face(Painter &p, Box box) override;
    std::string says() const override;
    std::string caption() const override;
    uint32_t caption_color() const override { return known() ? ink() : muted(); }

private:
    std::vector<std::string> sides() const;
    AttitudeOptions _options;
    MaybeTween _pitch, _roll;
};
Ref<Attitude> attitude(lv_obj_t *parent, AttitudeOptions options);

struct CompassOptions {
    std::string label{};
    std::string id{};                           // "compass" without a label
    Maybe heading{};             // Degrees clockwise from north. Which north that is, the app knows
    Maybe target{};              // Where it should point
    int points = 8;                             // How many of the compass have a name here: 4, 8 or 16
    bool fixed = false;                         // North stays up and a needle turns. Otherwise the rose turns, and up is where it points
    int size = 0;
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_calibrate{};       // Offered as <id>-calibrate, and has to be held: what it knew is gone then
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Compass final : public Faced {
public:
    Compass(lv_obj_t *parent, CompassOptions options);
    void set(Maybe heading);
    void set_target(Maybe degrees);
    Maybe heading() const { return _options.heading; }
    const char *id_endings() const override { return "-calibrate"; }

protected:
    void paint_face(Painter &p, Box box) override;
    std::string says() const override;
    std::string caption() const override;
    uint32_t caption_color() const override { return muted(); }

private:
    int degrees() const { return static_cast<int>(motion::around(measures::rounded(*_options.heading, 1))); }
    int point() const { return motion::point_of(static_cast<float>(degrees()), _options.points); }
    std::string turn_words() const;             // "29° to the right"
    CompassOptions _options;
    MaybeTween _at, _to;
};
Ref<Compass> compass(lv_obj_t *parent, CompassOptions options);

// The names of the 16 points, by their numbers from motion::point_of(): "west", and "W"
std::string point_name(int point);
std::string point_letters(int point);

enum class AxesKind : uint8_t { Acceleration, Rotation, Magnetism };

struct AxesOptions {
    std::string label{};
    std::string id{};                           // "axes" without a label
    AxesKind kind = AxesKind::Acceleration;     // What it is: in m/s², °/s or µT
    Maybe x{}, y{}, z{};
    std::string unit{};                         // The id of the unit to show: ms2 or g, dps or rads, ut or gauss. Left out: the first
    float range = 0;                            // Where a bar ends, in the first unit. 0: 20 m/s², 250 °/s or 100 µT
    float step = 0;                             // 0: that of the unit
    bool magnitude = true;                      // Across from the label: how much it is, whichever way
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_zero{};            // It is still now, whatever it says: offered as <id>-zero
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Three values as bars to both sides of zero: for an accelerometer, a gyroscope or a magnetometer
class Axes final : public Measured {
public:
    Axes(lv_obj_t *parent, AxesOptions options);
    void set(Maybe x, Maybe y, Maybe z);
    Maybe magnitude() const;     // In the first unit. Nothing unless all three are known
    const char *id_endings() const override { return "-zero"; }

protected:
    std::string says() const override;
    std::string value_text() const override { return magnitude() ? text(magnitude()) : std::string(" "); }
    bool has_notes() const override { return false; }
    int picture() const override;
    void paint_picture(Painter &p, Box box) override;

private:
    Quantity quantity() const { return static_cast<Quantity>(static_cast<int>(Quantity::Acceleration) + static_cast<int>(_options.kind)); }
    std::string text(Maybe value) const;        // With its unit. Two hyphens if it isn't known
    std::string number(float value) const;
    float range() const;
    AxesOptions _options;
    MaybeTween _x, _y, _z;
};
Ref<Axes> axes(lv_obj_t *parent, AxesOptions options);

} // namespace arx
