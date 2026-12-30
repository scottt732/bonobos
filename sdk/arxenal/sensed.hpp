#pragma once

#include <optional>
#include "controls.hpp"
#include "measures.hpp"

// What all displays of what a sensor says share. None of them reads a sensor, a clock or a radio: an app hands in what it knows, and
// what it doesn't know it leaves out. That is drawn as two hyphens and said as "not known", and never as 0
namespace arx {

// A part of a scale with a word. `from` is in it and `to` isn't. What is below the lowest belongs to that, and what is above the highest to that one
struct Zone {
    float from = 0, to = 0;
    std::string word{};             // The id of one in words.hpp, or an app's own words
    Tone tone = Tone::Neutral;
};
std::string zone_words(const Zone &zone);
const Zone *zone_at(const std::vector<Zone> &zones, float value);      // nullptr where there is none

// By the value as it is written in this unit, for zones in the first one: 19.97 °C is written as 67.9 °F, which is less than 68 °F, and so below a zone from 20 °C on
const Zone *zone_written(const std::vector<Zone> &zones, float value, const Unit &unit, float step);

std::string sentence(std::string words);        // With a capital, for what stands alone. Only a letter of ASCII
std::string written(float value, const Unit &unit, float step, bool with_unit = true);     // A value of the first unit in this one. Step 0: that of the unit

// "2 minutes ago", by the largest unit that it has
std::string age_words(int seconds);

class Sensed : public Component {
public:
    // How old what it shows is, in seconds, as the app says. It is written below, and nothing else follows from it. None: it isn't written
    void set_age(std::optional<int> seconds);
    std::optional<int> age() const { return _age; }
    std::string reads() const override;

protected:
    // `name` is its id if neither an id nor a label gives one
    Sensed(lv_obj_t *parent, const char *name, std::string id, const std::string &label, std::optional<int> age, int width);
    virtual std::string says() const = 0;           // What it shows, in words and without its label. Empty: it isn't known
    virtual Extent body(int width) = 0;             // Without what is below: how old it is, and what the sensor can be told
    virtual void paint_body(Painter &p, Box box) = 0;

    // Something that the sensor can be told, as a button of its own: <id><ending>. What can't be undone is held for a while
    void tell(const char *ending, const char *word, bool undone, std::function<void()> callback);
    void put_below(std::function<Ref<Component>()> make);       // Another component of its own. It is made once this has its id
    Component *below_it() const { return _part.get(); }

    Extent measure(int width) final;
    void paint(Painter &p) final;
    void restyled() override;
    void enabled_changed() override;
    int reach() const override { return theme().metrics.tiny ? 2 : theme().px(8); }     // What letters have below their line

    // Drawing that several share
    std::string head_text() const { return theme().skin.capitals ? capitals(label()) : label(); }
    uint32_t ink() const { return readable(theme().colors().background.on, behind()); }
    uint32_t muted() const { return readable(theme().colors().muted, behind()); }
    uint32_t color_of(Tone tone, float contrast = 3) const { return theme().skin.one_bit() ? 0xFFFFFF : readable(tone_color(theme(), tone), behind(), contrast); }
    // A number as large as fits, with a smaller unit after it, in the middle of the box or at its left
    void paint_number(Painter &p, Box box, const std::string &number, const std::string &unit, uint32_t color, Align align = Align::Center) const;
    bool _middle = false;                           // What is below stands in the middle

private:
    int age_height() const;
    std::optional<int> _age;
    std::function<Ref<Component>()> _makes;
    Ref<Component> _part;
    int _body = 0;
};

// A label with its value across from it, a picture below, and up to two notes under that: beside each other, or below if they don't fit
class Measured : public Sensed {
protected:
    using Sensed::Sensed;
    virtual std::string value_text() const = 0;     // Empty: it isn't known
    virtual uint32_t value_color() const { return ink(); }
    virtual std::string note() const { return {}; }
    virtual std::string aside() const { return {}; }
    virtual std::string title() const { return label(); }
    virtual bool has_notes() const { return true; }
    std::vector<std::string> tiny_notes(int width) const;       // Below each other there, as nothing fits beside another
    bool notes_fit(int width) const;                // Beside each other. If they don't, the second stands below the first
    virtual int picture() const = 0;                // How high it is
    virtual void paint_picture(Painter &p, Box box) = 0;
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;
    // The zones along a line with where the value is, or a track if there are none. `share` says where a value is, from 0 to 1
    void paint_zones(Painter &p, Box box, const std::vector<Zone> &zones, const std::function<float(float)> &share, bool known, float at, Tone tone) const;
};

// Something round or wide, with its label and a line of words under it. On a tiny screen they are beside it
class Faced : public Sensed {
protected:
    Faced(lv_obj_t *parent, const char *name, std::string id, const std::string &label, std::optional<int> age, int width, int size)
        : Sensed(parent, name, std::move(id), label, age, width), _size(size) { _middle = true; }
    virtual Extent face(int width) const;           // Square, unless it says something else
    virtual void paint_face(Painter &p, Box box) = 0;
    virtual std::string caption() const = 0;
    virtual uint32_t caption_color() const { return ink(); }
    Extent body(int width) override;
    void paint_body(Painter &p, Box box) override;

private:
    int _size;
};

// A value that may not be known, on its way to another. One that wasn't known is there at once
class MaybeTween {
public:
    MaybeTween(Component &owner, Maybe value) : _at(owner, value.value_or(0)), _known(value.has_value()) {}
    void go(Maybe to, uint32_t ms);
    void turn(Maybe to, uint32_t ms);        // The same for degrees: the shorter way around
    bool known() const { return _known; }
    float now() const { return _around && _at.now() == _at.target() ? *_around : _at.now(); }

private:
    Tween _at;
    bool _known;
    Maybe _around{};                        // Where a turn ends, as it was said: 270, and not 90 the other way around
};

} // namespace arx
