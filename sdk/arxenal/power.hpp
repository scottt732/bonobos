#pragma once

#include "places.hpp"
#include "sensed.hpp"
#include "sizes.hpp"

// What a device runs on, and where it is
namespace arx {

// Up to 10 percent nearly empty, up to 20 low. Nobody's standard: a start
std::vector<Zone> battery_zones();

struct BatteryOptions {
    std::string label{};
    Maybe level{};               // Percent
    bool charging = false;
    std::optional<int> left{};                  // Seconds until it is empty, or full while it is charging, as the app says
    std::vector<Zone> zones = battery_zones();
    int width = FILL;
    std::optional<int> age{};
};

class Battery final : public Measured {
public:
    Battery(lv_obj_t *parent, BatteryOptions options);
    void set(Maybe level, bool charging = false, std::optional<int> left = {});

protected:
    std::string says() const override;
    std::string value_text() const override;
    std::string note() const override;
    std::string aside() const override;
    int picture() const override { return sizes::BATTERY.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.level ? zone_at(_options.zones, measures::rounded(*_options.level, 1)) : nullptr; }
    BatteryOptions _options;
    MaybeTween _at;
};
Ref<Battery> battery(lv_obj_t *parent, BatteryOptions options);

enum class PowerPart : uint8_t { Voltage, Current, Power, Energy };

struct PowerMeterOptions {
    std::string label{};
    std::string id{};                           // "power-meter" without a label
    std::vector<PowerPart> shows{};             // Left out: voltage, current and power, and energy if it is there
    Maybe voltage{};             // V
    Maybe current{};             // A. Below 0 it goes the other way
    Maybe power{};               // W. It isn't worked out from the two before: with alternating current it is another number
    Maybe energy{};              // Wh
    EnergyUnit unit = EnergyUnit::Kwh;          // Of the energy
    bool block = false;                         // Two beside each other. Otherwise all are in one row
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_reset{};           // The energy counts from 0 again: offered as <id>-reset, and has to be held
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class PowerMeter final : public Sensed {
public:
    PowerMeter(lv_obj_t *parent, PowerMeterOptions options);
    void set(Maybe voltage, Maybe current, Maybe power, Maybe energy = {});
    const char *id_endings() const override { return "-reset"; }

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    struct Cell {
        const char *name;                       // The id of its word
        std::string number, unit;               // No number: it isn't known
    };
    std::vector<Cell> cells() const;
    int columns() const;
    int cell_height() const;
    PowerMeterOptions _options;
};
Ref<PowerMeter> power_meter(lv_obj_t *parent, PowerMeterOptions options);

enum class Fix : uint8_t {
    Unknown,            // The receiver hasn't said anything
    None,               // It is looking for satellites
    Two,                // It knows where it is, but not how high
    Three,
};

struct PositionOptions {
    std::string label{};
    Fix fix = Fix::Unknown;
    std::optional<int> satellites{};            // That it uses
    double latitude = 0, longitude = 0;         // Degrees, north and east are more than 0. They count with a fix only
    PlaceForm form = PlaceForm::Decimal;
    Maybe altitude{};            // Metres
    LengthUnit altitude_unit = LengthUnit::M;
    Maybe speed{};               // m/s, over the ground
    SpeedUnit speed_unit = SpeedUnit::Kmh;
    Maybe course{};              // Degrees clockwise from north: where it goes, not where it points
    int width = FILL;
    std::optional<int> age{};
};

// Where it is, from a satellite receiver
class Position final : public Sensed {
public:
    Position(lv_obj_t *parent, PositionOptions options);
    void set(Fix fix, double latitude, double longitude);
    void set_satellites(std::optional<int> satellites);
    void set_moving(Maybe speed, Maybe course, Maybe altitude = {});
    bool known() const { return _options.fix >= Fix::Two && places::is_place(_options.latitude, _options.longitude); }

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    std::string fix_words() const;
    std::string place(bool north) const;        // "52.51630° N"
    std::string moving() const;                 // "14 km/h, 271° W, 34 m"
    PositionOptions _options;
};
Ref<Position> position(lv_obj_t *parent, PositionOptions options);

} // namespace arx
