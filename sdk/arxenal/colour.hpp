#pragma once

#include <array>
#include "colour_math.hpp"
#include "field.hpp"
#include "overlay.hpp"
#include "pickers.hpp"

// Colours: as text, by their parts, from a few, and with an alpha channel. colour_math.hpp has the arithmetic, and
// pickers.hpp the picker
namespace arx {

struct ColorFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "#000000";               // In any form that colour::parse() reads. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    bool alpha = false;                         // Eight digits instead of six, and a swatch that shows what is behind
    int width = FILL;
    std::function<void(const std::string &text, uint32_t rgba)> on_change{};
    std::function<void(const std::string &text, uint32_t rgba)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Why a text isn't a colour here
Reason why_not_color(const std::string &text, bool alpha);

// A colour as text. Each hex digit is a part.
class ColorField final : public Field {
public:
    ColorField(lv_obj_t *parent, ColorFieldOptions options);
    std::string value() const { return has_value() ? as_text() : std::string(); }
    uint32_t rgba() const { return has_value() ? _rgba : 0; }          // Seen through all the way while there is none
    // Doesn't call back. False, and nothing changed, if it isn't a colour, or has an alpha channel where none is wanted
    bool set_value(const std::string &text);
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override { return text.empty() ? no_value() : why_not_color(text, _options.alpha); }
    int parts() const override { return _options.alpha ? 8 : 6; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value(), rgba()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int) const override { return letter == '#' ? 0 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;          // Which channel the dial is on
    bool has_note() const override { return true; }
    int aside() const override;
    void paint_aside(Painter &p, Box box, uint32_t ground) override;

private:
    std::string as_text() const { return _options.alpha ? colour::rgba_text(_rgba) : colour::rgb_text(colour::rgb_of(_rgba)); }
    void begin_again() override { _rgba = 0x000000FF; }
    ColorFieldOptions _options;
    uint32_t _rgba = 0x000000FF;
};
Ref<ColorField> color_field(lv_obj_t *parent, ColorFieldOptions options);

// What the next two share: tracks below each other, each with the colours that it goes through. Turning goes from one to the
// next and on. A press holds one, and turning then changes it. The next press, a tap beside or back() lets go, nothing else.
class ColorTracks : public Component {
public:
    Box stop_box(int stop) const override { return stops() == 1 ? bounds() : row_box(stop); }
    bool holds() const override { return true; }
    bool can_use(int stop) const override { return !off(part_name(stop)); }
    void turned(int steps) override;
    bool lets_go_by_itself() const override { return false; }
    std::optional<PartMark> part_mark(const std::string &part) const override;

protected:
    void parts_changed() override;
    bool part_is_off(int track) const override { return !can_use(track); }
    virtual std::string part_name(int) const { return {}; }         // What others and an app call this one: "red"
    ColorTracks(lv_obj_t *parent, std::string id, std::string label, int width);
    virtual int value_of(int track) const = 0;
    virtual int most_of(int track) const = 0;
    virtual bool circles(int) const { return false; }               // After its end it starts over
    virtual int notch_of(int track) const = 0;                      // What one step of the dial adds
    virtual void put(int track, int value) = 0;                     // From a person
    virtual void paint_track(Painter &p, Box box, int track) const = 0;
    virtual uint32_t fill_of(int track) const = 0;                  // In what is dragged
    virtual std::string letter_of(int) const { return {}; }     // Before it. Then its number is after it
    virtual std::string words() const = 0;                          // Across from the label

    Result perform_track(int track, const Operation &operation);    // Set by its value, and nudge
    Extent measure(int width) override;
    void paint(Painter &p) override;
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int stop) const override;

private:
    int head() const;
    int row() const;
    Box row_box(int track) const;
    Box track_box(int track) const;
    int on() const { return LV_CLAMP(0, stage()->focused() == this ? stage()->focused_stop() : 0, stops() - 1); }
    int turned_to(int track, int by) const;
    int _grip = -1;                     // The track that a finger took hold of
};

struct AlphaSliderOptions {
    std::string label{};
    std::string id{};
    uint32_t color = 0x000000;
    int value = 100;                            // Percent. 0 is clear, 100 opaque
    int width = FILL;
    std::function<void(int percent)> on_change{};
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// How much of a colour there is
class AlphaSlider final : public ColorTracks {
public:
    AlphaSlider(lv_obj_t *parent, AlphaSliderOptions options);
    int value() const { return _options.value; }
    void set_value(int percent);                // Doesn't call back
    void set_color(uint32_t rgb);
    Reason why_not(const std::string &text) const;      // "40" and "40%" are fine
    int stops() const override { return 1; }
    void describe(std::vector<Affordance> &to) const override;

protected:
    int value_of(int) const override { return _options.value; }
    int most_of(int) const override { return 100; }
    int notch_of(int) const override { return 2; }
    void put(int track, int value) override;
    void paint_track(Painter &p, Box box, int track) const override;
    uint32_t fill_of(int track) const override;
    std::string words() const override { return std::to_string(_options.value) + "%"; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    AlphaSliderOptions _options;
};
Ref<AlphaSlider> alpha_slider(lv_obj_t *parent, AlphaSliderOptions options);

enum class ColorSpace : uint8_t {
    Rgb,            // Red, green and blue, 0 to 255
    Hsv,            // Hue 0 to 359, saturation and value 0 to 100
    Hsl,            // Hue 0 to 359, saturation and lightness 0 to 100
};

struct ChannelsOptions {
    std::string label{};
    std::string id{};
    std::string value = "#000000";              // In any form that colour::parse() reads
    ColorSpace space = ColorSpace::Rgb;
    bool alpha = false;                         // A fourth one, 0 to 100
    int step = 0;                               // What a step of the dial adds. 0: 5 of 255, 4 degrees or 2 percent
    int width = FILL;
    std::function<void(const std::string &text, uint32_t rgba)> on_change{};
    std::vector<DisabledPart> disabled_parts{};         // "red", "green", "blue", or "hue", "saturation", "light", "value", and "alpha"
    std::string marked_part{};      // The same words: Component::set_marked_part()
    bool marked_part_held = false;
    std::vector<PartName> part_names{};         // What the app calls them: Component::set_part_names()
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A colour by its parts, each with its number
class Channels final : public ColorTracks {
public:
    Channels(lv_obj_t *parent, ChannelsOptions options);
    std::string value() const { return _options.alpha ? colour::rgba_text(_rgba) : colour::rgb_text(colour::rgb_of(_rgba)); }
    uint32_t rgba() const { return _rgba; }
    // Doesn't call back. False, and nothing changed, if it isn't a colour, or has an alpha channel where none is wanted
    bool set_value(const std::string &text);
    int channel(int index) const { return value_of(index); }
    Reason why_not(const std::string &text) const { return why_not_color(text, _options.alpha); }
    int stops() const override { return _options.alpha ? 4 : 3; }
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-red -green -blue -hue -saturation -value -light -alpha"; }

protected:
    int value_of(int track) const override;
    int most_of(int track) const override;
    bool circles(int track) const override { return track == 0 && _options.space != ColorSpace::Rgb; }
    int notch_of(int track) const override;
    void put(int track, int value) override;
    void paint_track(Painter &p, Box box, int track) const override;
    uint32_t fill_of(int track) const override;
    std::string letter_of(int track) const override;
    std::string words() const override { return value(); }
    std::string part_name(int track) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    using Parts = std::array<float, 3>;
    void be(uint32_t rgba);
    const char *word_of(int track) const;
    uint32_t color_of(const std::array<float, 3> &parts) const;
    Parts split(uint32_t rgba) const;
    ChannelsOptions _options;
    uint32_t _rgba = 0x000000FF;
    // As fine as they were, so that changing one doesn't move the others. Hue in degrees, percent, or up to 255
    std::array<float, 3> _parts{};
};
Ref<Channels> channels(lv_obj_t *parent, ChannelsOptions options);

struct Swatch {
    std::string color{};                        // In any form that colour::parse() reads
    std::string name{};                         // For others. Left out: the colour as text
};

struct SwatchesOptions {
    std::string label{};
    std::string id{};
    std::vector<Swatch> colors{};               // What isn't a colour, or is there already, is left out
    std::string value{};                        // Which one is chosen. Empty: none
    int remember = 0;                           // So many of the last colours that use() was called with, in a row of their own
    int width = FILL;
    std::function<void(const std::string &text, uint32_t rgba)> on_change{};
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A few colours to choose from. A press chooses one.
class Swatches final : public Component {
public:
    static constexpr int MOST = 24;             // `most` in the catalogue's shown_as.json: a list with more isn't for it
    Swatches(lv_obj_t *parent, SwatchesOptions options);
    std::string value() const { return _chosen < 0 ? std::string() : color_text(_all[static_cast<size_t>(_chosen)].rgba); }     // Empty: none
    int chosen() const { return _chosen; }
    bool choose(const std::string &text);       // Doesn't call back. Empty for none. False, and nothing changed, if it isn't there
    // A colour from somewhere else, such as a picker. It is chosen, and if it isn't there it comes first among the last ones,
    // and the oldest goes. Doesn't call back. False, and nothing changed, if it isn't a colour
    bool use(const std::string &text);
    std::vector<std::string> remembered() const;
    // Others in place of those it was made with. What is chosen and where the dial is stay, by the colour. A chosen one that is gone isn't
    // chosen any more. Doesn't call back
    void set_colors(std::vector<Swatch> colors);
    Reason why_not(const std::string &text) const;      // It isn't a colour, or not one of these
    int stops() const override { return static_cast<int>(_all.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    struct One {
        uint32_t rgba;
        std::string name;
    };
    static std::string color_text(uint32_t rgba) { return colour::alpha_of(rgba) == 255 ? colour::rgb_text(colour::rgb_of(rgba)) : colour::rgba_text(rgba); }
    int find(uint32_t rgba) const;
    void rearrange(const std::vector<One> &before);        // It has others now
    int head() const;
    int columns(int width) const;
    int rows(int count, int width) const { return (count + columns(width) - 1) / columns(width); }
    Extent cell() const;
    int gap() const;
    SwatchesOptions _options;
    std::vector<One> _all;                      // The fixed ones, then the last ones that were used
    int _fixed = 0, _chosen = -1;
};
Ref<Swatches> swatches(lv_obj_t *parent, SwatchesOptions options);

struct ColorWellOptions {
    std::string label{};
    std::string id{};
    std::string value = "#000000";              // In any form that colour::parse() reads
    bool alpha = false;
    ColorLayout layout = ColorLayout::Square;   // Of the picker
    int width = FILL;
    std::function<void(const std::string &text, uint32_t rgba)> on_change{};
    std::function<void(const std::string &text, uint32_t rgba)> on_done{};              // Its picker was closed with another colour in it, or somebody gave one as text
    bool changed = false;           // Not sent yet: Component::set_changed()
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A row of a settings page with a colour at its end. A press opens a picker in a sheet, and what is set there counts at once.
class ColorWell final : public Component {
public:
    ColorWell(lv_obj_t *parent, ColorWellOptions options);
    std::string value() const { return _options.alpha ? colour::rgba_text(_rgba) : colour::rgb_text(colour::rgb_of(_rgba)); }
    uint32_t rgba() const { return _rgba; }
    // Doesn't call back. False, and nothing changed, if it isn't a colour, or has an alpha channel where none is wanted
    bool set_value(const std::string &text);
    Reason why_not(const std::string &text) const { return why_not_color(text, _options.alpha); }
    void open();
    int stops() const override { return 1; }
    void activate(int) override { open(); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void picked(uint32_t rgba);
    void closed();                              // Its picker is
    void changed() override { Component::changed(); _begun.is(value(), _by_hand); }
    Begun _begun;
    bool _by_hand = false;
    ColorWellOptions _options;
    uint32_t _rgba = 0x000000FF;
    Ref<ColorPicker> _picker;
};
Ref<ColorWell> color_well(lv_obj_t *parent, ColorWellOptions options);

} // namespace arx
