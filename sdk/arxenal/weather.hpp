#pragma once

#include "air.hpp"
#include "orient.hpp"
#include "sensed.hpp"
#include "sizes.hpp"

// The air and the weather. air.hpp has what follows from what is measured
namespace arx {

struct ThermometerOptions {
    std::string label{};
    Maybe value{};               // °C
    TemperatureUnit unit = TemperatureUnit::C;
    float min = -20, max = 50;                  // The ends of its scale, in °C
    float step = 0;                             // How exact it is written. 0: that of the unit, a tenth
    std::vector<Zone> zones{};                  // In °C. None: what is too warm depends on what it measures
    Maybe feels{};               // How it feels, in °C, as the app says: air::heat_index() and wind_chill()
    Tone tone = Tone::Danger;                   // Where there are no zones
    int width = FILL;
    std::optional<int> age{};
};

class Thermometer final : public Measured {
public:
    Thermometer(lv_obj_t *parent, ThermometerOptions options);
    void set(Maybe value, Maybe feels = {});

protected:
    std::string says() const override;
    std::string value_text() const override { return text(_options.value); }
    std::string note() const override;
    std::string aside() const override;
    bool has_notes() const override { return !_options.zones.empty() || _options.feels || !_options.value; }
    int picture() const override { return sizes::ZONES.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    std::string text(const Maybe &value) const;
    const Zone *zone() const { return _options.value ? zone_written(_options.zones, *_options.value, measures::unit_at(Quantity::Temperature, static_cast<int>(_options.unit)), _options.step) : nullptr; }
    ThermometerOptions _options;
    MaybeTween _at;
};
Ref<Thermometer> thermometer(lv_obj_t *parent, ThermometerOptions options);

// Below 30 percent dry, and from 60 percent on humid. The limits follow what the U.S. Environmental Protection Agency says of mould in homes: keep it below 60, and best from 30 to 50.
// It has no words for them: "dry", "comfortable" and "humid" are this kit's
std::vector<Zone> humidity_zones();

struct HygrometerOptions {
    std::string label{};
    Maybe value{};               // Relative humidity in percent
    Maybe temperature{};         // °C. With it the dew point is there, too
    TemperatureUnit unit = TemperatureUnit::C;  // Of the dew point
    std::vector<Zone> zones = humidity_zones();
    int width = FILL;
    std::optional<int> age{};
};

class Hygrometer final : public Measured {
public:
    Hygrometer(lv_obj_t *parent, HygrometerOptions options);
    void set(Maybe value, Maybe temperature = {});
    Maybe dew_point() const;     // °C

protected:
    std::string says() const override;
    std::string value_text() const override;
    std::string note() const override;
    std::string aside() const override;
    int picture() const override { return sizes::ZONES.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.value ? zone_at(_options.zones, measures::rounded(*_options.value, 1)) : nullptr; }
    HygrometerOptions _options;
    MaybeTween _at;
};
Ref<Hygrometer> hygrometer(lv_obj_t *parent, HygrometerOptions options);

// How the pressure changed in three hours, in hPa: the words and limits of the marine forecasts of the British weather service (the Met Office). It gives no number for "steady": here that
// is less than 0.1 hPa, as slowly begins there. Others draw the lines elsewhere: with the Irish one it is steady up to 0.4 hPa
std::vector<Zone> pressure_trends();

struct BarometerOptions {
    std::string label{};
    Maybe value{};               // hPa
    PressureUnit unit = PressureUnit::Hpa;
    float min = 960, max = 1060;                // The ends of its scale, in hPa
    float step = 0;                             // 0: that of the unit
    std::vector<measures::Sample> samples{};    // What it was before, the oldest first: when, in seconds, and hPa. With three hours of them it says how it changes
    std::vector<Zone> trends = pressure_trends();       // By the change in three hours, in hPa
    int size = 0;
    int width = FILL;
    std::optional<int> age{};
};

class Barometer final : public Faced {
public:
    static constexpr int HOURS = 3;             // What a trend goes by everywhere
    Barometer(lv_obj_t *parent, BarometerOptions options);
    void set(Maybe value);
    void set_samples(std::vector<measures::Sample> samples);
    Maybe change() const;        // hPa in three hours. Nothing if the samples don't go back that far

protected:
    void paint_face(Painter &p, Box box) override;
    std::string says() const override;
    std::string caption() const override;
    uint32_t caption_color() const override { return _options.value ? ink() : muted(); }

private:
    std::string text(float value, bool exact) const;
    std::string trend() const;                  // "rising slowly, 1.2 hPa in 3 hours"
    BarometerOptions _options;
    MaybeTween _at;
};
Ref<Barometer> barometer(lv_obj_t *parent, BarometerOptions options);

struct AltimeterOptions {
    std::string label{};
    std::string id{};                           // "altimeter" without a label
    Maybe pressure{};            // hPa, where it is
    float reference = 1013.25f;                 // hPa at sea level. The height follows from both
    LengthUnit unit = LengthUnit::M;
    PressureUnit reference_unit = PressureUnit::Hpa;
    float step = 1;                             // How exact the height is written
    int width = FILL;
    std::optional<int> age{};
    std::function<void(float reference)> on_reference{};        // A person set another one, in hPa: <id>-reference. Without it, it is only shown
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// How high it is, by the pressure of the air. As that changes with the weather, it has to be told what it is at sea level
class Altimeter final : public Sensed {
public:
    Altimeter(lv_obj_t *parent, AltimeterOptions options);
    void set(Maybe pressure);
    void set_reference(float reference);        // Doesn't call back
    float reference() const { return _options.reference; }
    Maybe altitude() const;      // Metres. Nothing outside of what the formula is for
    const char *id_endings() const override { return "-reference"; }

protected:
    std::string says() const override;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    std::string number() const;
    AltimeterOptions _options;
};
Ref<Altimeter> altimeter(lv_obj_t *parent, AltimeterOptions options);

enum class AirKind : uint8_t {
    Co2,                // Parts per million
    Voc,                // Sensirion's index from 1 to 500: 100 is what it was on average in the last day
    Particles,          // Up to 2.5 µm (PM2.5), in µg/m³
};
// What is good depends on who says so. Carbon dioxide goes by the guide values of the German environment agency (2008), 1000 and 2000 ppm, for the air as it is at the moment. Particles go by
// the guideline of the World Health Organization of 2021, 15 µg/m³, and its first interim target, 75: both are for the mean of 24 hours, so hand in that and not what the sensor says this
// second. For the index there are no such values, only its average: more than usual, or not. None of these is the air quality index of a country
std::vector<Zone> air_zones(AirKind kind);

struct AirQualityOptions {
    AirKind kind = AirKind::Co2;
    std::string label{};                        // Left out: what it measures
    std::string id{};                           // "air-quality" without a label
    Maybe value{};
    std::vector<Zone> zones{};                  // Left out: air_zones() of its kind
    float min = 0, max = 0;                     // The ends of its scale. The same: 400 to 2600 ppm, 0 to 500, or 0 to 100 µg/m³
    int width = FILL;
    std::optional<int> age{};
    std::function<void()> on_calibrate{};       // It is in fresh air now: offered as <id>-calibrate, and has to be held
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class AirQuality final : public Measured {
public:
    AirQuality(lv_obj_t *parent, AirQualityOptions options);
    void set(Maybe value);
    const char *id_endings() const override { return "-calibrate"; }

protected:
    std::string says() const override;
    std::string title() const override;
    std::string value_text() const override;
    std::string note() const override { return zone() ? zone_words(*zone()) : std::string(); }
    int picture() const override { return sizes::ZONES.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.value ? zone_at(_options.zones, measures::rounded(*_options.value, 1)) : nullptr; }
    float share(float value) const;
    AirQualityOptions _options;
    MaybeTween _at;
};
Ref<AirQuality> air_quality(lv_obj_t *parent, AirQualityOptions options);

enum class LightKind : uint8_t {
    Lux,                // Illuminance. Its scale is logarithmic, as eyes are
    Uv,                 // The global solar UV index
};
// Lux: the ranges that Microsoft gives for light sensors, which are rough. UV: the exposure categories of the World Health Organization's index (2002), which goes by
// whole numbers. It has a colour of its own for each of the five; the tones here are this kit's
std::vector<Zone> light_zones(LightKind kind);

struct LightLevelOptions {
    LightKind kind = LightKind::Lux;
    std::string label{};                        // Left out: what it measures
    Maybe value{};
    std::vector<Zone> zones{};                  // Left out: light_zones() of its kind
    int width = FILL;
    std::optional<int> age{};
};

class LightLevel final : public Measured {
public:
    LightLevel(lv_obj_t *parent, LightLevelOptions options);
    void set(Maybe value);

protected:
    std::string says() const override;
    std::string title() const override;
    std::string value_text() const override;
    std::string note() const override { return zone() ? zone_words(*zone()) : std::string(); }
    int picture() const override { return sizes::ZONES.of(theme()); }
    void paint_picture(Painter &p, Box box) override;

private:
    const Zone *zone() const { return _options.value ? zone_at(_options.zones, measures::rounded(*_options.value, 1)) : nullptr; }
    float share(float value) const;
    LightLevelOptions _options;
    MaybeTween _at;
};
Ref<LightLevel> light_level(lv_obj_t *parent, LightLevelOptions options);

// The Beaufort scale in m/s, from calm to hurricane, for the wind on average 10 m above the ground: WMO-No. 8, Guide to Instruments and Methods of Observation, chapter 5. The tones are
// this kit's
std::vector<Zone> beaufort();

struct WindOptions {
    std::string label{};
    Maybe speed{};               // m/s, on average
    Maybe from{};                // Degrees clockwise from north: where it comes from, as everybody says it
    Maybe gust{};                // m/s
    SpeedUnit unit = SpeedUnit::Ms;
    std::vector<Zone> zones = beaufort();       // By the speed in m/s. One without a word: only the number
    int points = 8;                             // How many points of the compass have a name: 4, 8 or 16
    int size = 0;
    int width = FILL;
    std::optional<int> age{};
};

// How fast the wind is, and where it comes from, with north up
class Wind final : public Faced {
public:
    Wind(lv_obj_t *parent, WindOptions options);
    void set(Maybe speed, Maybe from, Maybe gust = {});

protected:
    void paint_face(Painter &p, Box box) override;
    std::string says() const override;
    std::string caption() const override;
    uint32_t caption_color() const override { return _options.speed ? ink() : muted(); }

private:
    std::string text(float speed) const;
    std::string number(float speed) const;
    std::string about() const;                  // "gentle breeze, from the west, gusts 12 m/s"
    WindOptions _options;
    MaybeTween _from;
};
Ref<Wind> wind(lv_obj_t *parent, WindOptions options);

} // namespace arx
