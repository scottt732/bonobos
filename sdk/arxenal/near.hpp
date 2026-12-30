#pragma once

#include "sensed.hpp"
#include "sizes.hpp"

// What is around, in and on something: how far, whether somebody is there, how full, how heavy. And a pulse
namespace arx {

struct DistanceOptions {
    std::string label{};
    Maybe value{};               // Metres. Beyond `max`: out of range, which isn't the same as not known
    float min = 0, max = 4;                     // What the sensor can see, in metres
    Maybe near_at{};             // Up to so many metres it is near
    LengthUnit unit = LengthUnit::M;
    float step = 0;                             // 0: that of the unit
    int width = FILL;
    std::optional<int> age{};
};

// How far something is from an ultrasonic or a time-of-flight sensor
class Distance final : public Measured {
public:
    Distance(lv_obj_t *parent, DistanceOptions options);
    void set(Maybe value);
    bool in_range() const { return _options.value && *_options.value >= _options.min && *_options.value <= _options.max; }
    bool is_near() const { return in_range() && _options.near_at && *_options.value <= *_options.near_at; }

protected:
    std::string says() const override;
    std::string value_text() const override;
    uint32_t value_color() const override { return is_near() ? color_of(Tone::Warning, 4.5f) : in_range() ? ink() : muted(); }
    std::string note() const override;
    int picture() const override { return sizes::DISTANCE.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    std::string text(float value) const;
    DistanceOptions _options;
    MaybeTween _at;
};
Ref<Distance> distance(lv_obj_t *parent, DistanceOptions options);

struct PresenceOptions {
    std::string label{};
    std::optional<bool> there{};                // Whether somebody is
    std::string since{};                        // Since when that is so, as the app writes a time: "14:05"
    int width = FILL;
    std::optional<int> age{};
};

// Whether somebody is there, from a radar or an infrared sensor
class Presence final : public Sensed {
public:
    Presence(lv_obj_t *parent, PresenceOptions options);
    void set(std::optional<bool> there, std::string since = {});

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    std::string state() const { return word(!_options.there ? "not_known" : *_options.there ? "somebody" : "nobody"); }
    PresenceOptions _options;
};
Ref<Presence> presence(lv_obj_t *parent, PresenceOptions options);

struct TankMark {
    float at = 0;                               // Percent
    std::string label{};
};

struct TankOptions {
    std::string label{};
    Maybe level{};               // Percent
    float capacity = 0;                         // Litres when it is full. 0: only the percentage is written
    VolumeUnit unit = VolumeUnit::L;
    std::vector<Zone> zones{};                  // By the percentage. What is bad depends on what is in it: water that runs out, or waste that runs over
    std::vector<TankMark> marks{};              // Lines at its side
    Tone tone = Tone::Primary;                  // Where there are no zones
    int height = 0;                             // Of the vessel. 0: 170 pixels on a 466 pixel screen
    int width = FILL;
    std::optional<int> age{};
};

// How full something is
class Tank final : public Sensed {
public:
    Tank(lv_obj_t *parent, TankOptions options);
    void set(Maybe level);

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.level ? zone_at(_options.zones, measures::rounded(*_options.level, 1)) : nullptr; }
    std::string percent() const;
    std::string amount() const;                 // "84 of 120 l"
    TankOptions _options;
    MaybeTween _at;
};
Ref<Tank> tank(lv_obj_t *parent, TankOptions options);

struct ScaleOptions {
    std::string label{};
    std::string id{};                           // "scale" without a label
    Maybe weight{};              // Grams, without the tare
    bool stable = true;                         // It doesn't change any more
    float tare = 0;                             // Grams that were taken away. 0: none
    float capacity = 0;                         // The most it can carry, in grams, with the tare. 0: it isn't said. Beyond that there is no weight
    MassUnit unit = MassUnit::G;
    float step = 0;                             // 0: that of the unit
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_tare{};            // What is on it now counts as nothing: offered as <id>-tare
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Scale final : public Sensed {
public:
    Scale(lv_obj_t *parent, ScaleOptions options);
    void set(Maybe weight, bool stable = true);
    void set_tare(float tare);
    bool too_heavy() const { return _options.weight && _options.capacity > 0 && *_options.weight + _options.tare > _options.capacity; }
    const char *id_endings() const override { return "-tare"; }

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    std::string text(float weight, bool with_unit) const;
    std::string note() const;
    ScaleOptions _options;
};
Ref<Scale> scale(lv_obj_t *parent, ScaleOptions options);

struct PulseOptions {
    std::string label{};
    bool worn = true;                           // False: it isn't on a finger or a wrist, so there is nothing to measure
    Maybe rate{};                // Beats per minute
    Maybe oxygen{};              // Percent
    bool with_oxygen = false;                   // It can measure that, too. It is written as not known until it is
    std::vector<Zone> zones{};                  // By the beats. None: the kit has no opinion on anybody's heart
    int width = FILL;
    std::optional<int> age{};
};

// A pulse, and the oxygen in the blood. It shows what a sensor says, and isn't for a diagnosis
class Pulse final : public Sensed {
public:
    Pulse(lv_obj_t *parent, PulseOptions options);
    void set(Maybe rate, Maybe oxygen = {});
    void set_worn(bool worn);                   // What was measured before is gone if it isn't

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.worn && _options.rate ? zone_at(_options.zones, measures::rounded(*_options.rate, 1)) : nullptr; }
    std::string note() const;
    PulseOptions _options;
};
Ref<Pulse> pulse(lv_obj_t *parent, PulseOptions options);

} // namespace arx
