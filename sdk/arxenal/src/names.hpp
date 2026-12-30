#pragma once

// What the catalogue calls the values of the kit's enums and its icons, in the order of each enum. The only list of them: what makes a component from data reads it one way, and what writes the
// catalogue the other
#include <cstddef>
#include <string>
#include "../arxenal.hpp"

namespace arx {

struct NameList {
    const char *const *all;
    size_t count;
};
template <class E> struct Listed;
template <> struct Listed<Variant> { static constexpr const char *const all[] = {"solid", "soft", "outline", "ghost"}; };
template <> struct Listed<Tone> { static constexpr const char *const all[] = {"primary", "neutral", "success", "warning", "danger"}; };
template <> struct Listed<Size> { static constexpr const char *const all[] = {"small", "medium", "large"}; };
template <> struct Listed<Align> { static constexpr const char *const all[] = {"left", "center", "right"}; };
template <> struct Listed<Trailing> { static constexpr const char *const all[] = {"none", "chevron", "switch", "check"}; };
template <> struct Listed<SkeletonShape> { static constexpr const char *const all[] = {"line", "circle", "box"}; };
template <> struct Listed<KeyLayout> { static constexpr const char *const all[] = {"text", "email", "url", "number", "hex", "digits"}; };
template <> struct Listed<KeyPage> { static constexpr const char *const all[] = {"letters", "numbers", "signs"}; };
template <> struct Listed<ColorLayout> { static constexpr const char *const all[] = {"ring", "square", "sliders"}; };
template <> struct Listed<ColorSpace> { static constexpr const char *const all[] = {"rgb", "hsv", "hsl"}; };
template <> struct Listed<Ipv4Kind> { static constexpr const char *const all[] = {"any", "host", "private"}; };
template <> struct Listed<net::Family> { static constexpr const char *const all[] = {"v4", "v6"}; };
template <> struct Listed<Trend> { static constexpr const char *const all[] = {"none", "up", "down"}; };
template <> struct Listed<qr::Level> { static constexpr const char *const all[] = {"low", "medium", "quartile", "high"}; };
template <> struct Listed<DateOrder> { static constexpr const char *const all[] = {"day_month_year", "month_day_year", "year_month_day"}; };
template <> struct Listed<TemperatureUnit> { static constexpr const char *const all[] = {"c", "f", "k"}; };
template <> struct Listed<PressureUnit> { static constexpr const char *const all[] = {"hpa", "kpa", "inhg", "mmhg"}; };
template <> struct Listed<LengthUnit> { static constexpr const char *const all[] = {"m", "cm", "ft", "in"}; };
template <> struct Listed<SpeedUnit> { static constexpr const char *const all[] = {"ms", "kmh", "mph", "kn"}; };
template <> struct Listed<MassUnit> { static constexpr const char *const all[] = {"g", "kg", "oz", "lb"}; };
template <> struct Listed<VolumeUnit> { static constexpr const char *const all[] = {"l", "m3", "gal", "impgal"}; };
template <> struct Listed<EnergyUnit> { static constexpr const char *const all[] = {"wh", "kwh", "kj"}; };
template <> struct Listed<AxesKind> { static constexpr const char *const all[] = {"acceleration", "rotation", "magnetism"}; };
template <> struct Listed<AirKind> { static constexpr const char *const all[] = {"co2", "voc", "particles"}; };
template <> struct Listed<LightKind> { static constexpr const char *const all[] = {"lux", "uv"}; };
template <> struct Listed<PowerPart> { static constexpr const char *const all[] = {"voltage", "current", "power", "energy"}; };
template <> struct Listed<Fix> { static constexpr const char *const all[] = {"unknown", "none", "two", "three"}; };
template <> struct Listed<PlaceForm> { static constexpr const char *const all[] = {"decimal", "minutes", "seconds"}; };
template <> struct Listed<DrawerSide> { static constexpr const char *const all[] = {"left", "right"}; };
template <> struct Listed<FillFrom> { static constexpr const char *const all[] = {"zero", "start", "none"}; };
template <> struct Listed<TakesHold> { static constexpr const char *const all[] = {"pickup", "jump", "scaled"}; };
template <> struct Listed<MiddleC> { static constexpr const char *const all[] = {"c3", "c4"}; };
template <> struct Listed<WaveShape> { static constexpr const char *const all[] = {"none", "sine", "triangle", "saw", "saw_down", "square"}; };
template <> struct Listed<KeyNames> { static constexpr const char *const all[] = {"none", "c", "all"}; };
template <> struct Listed<ClipState> { static constexpr const char *const all[] = {"empty", "stopped", "queued", "playing", "recording"}; };
template <> struct Listed<LaneHand> { static constexpr const char *const all[] = {"none", "left", "right"}; };
template <> struct Listed<LaneState> { static constexpr const char *const all[] = {"waiting", "due", "hit", "missed"}; };
template <> struct Listed<SurfaceMode> { static constexpr const char *const all[] = {"pads", "faders", "drums", "free"}; };
template <> struct Listed<MidiKind> { static constexpr const char *const all[] = {"note_on", "note_off", "poly_pressure", "control", "program", "pressure", "bend", "clock", "start", "continue", "stop", "sysex", "other"}; };

template <class E> constexpr NameList names_of() { return {Listed<E>::all, sizeof(Listed<E>::all) / sizeof(const char *)}; }
template <class E, size_t = sizeof(Listed<E>)> std::string name_of(E one) { return Listed<E>::all[static_cast<size_t>(one)]; }

#define ARX_ICONS(X) \
    X(play) X(pause) X(stop) X(next) X(previous) X(plus) X(minus) X(check) X(cross) X(chevron_right) X(chevron_left) X(chevron_down) \
    X(chevron_up) X(arrow_left) X(arrow_right) X(menu) X(more) X(search) X(heart) X(star) X(sun) X(moon) X(bulb) X(lock) X(bell) X(mic) \
    X(speaker) X(mute) X(clock) X(calendar) X(wifi) X(battery) X(drop) X(flame) X(home) X(person) X(music) X(settings) X(trash) X(info) \
    X(warning) X(power) X(refresh) X(grid) X(edit) X(share) X(backspace) X(repeat) X(shuffle) X(snow) X(eye) X(bolt) X(record) X(metronome) X(split) X(several)

struct NamedIcon {
    const char *name;
    const Icon *icon;
};
#define ARX_NAMED_ICON(name) {#name, &icons::name},
inline const NamedIcon NAMED_ICONS[] = {ARX_ICONS(ARX_NAMED_ICON)};
#undef ARX_NAMED_ICON
inline const Icon *icon_named(const std::string &name)     // nullptr if there is none
{
    for (const NamedIcon &one : NAMED_ICONS) {
        if (one.name == name) {
            return one.icon;
        }
    }
    return nullptr;
}

} // namespace arx
