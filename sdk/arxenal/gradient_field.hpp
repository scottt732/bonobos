#pragma once

#include "colour.hpp"
#include "gradient.hpp"

// A gradient to make. gradient.hpp has what needs no screen
namespace arx {

struct GradientFieldOptions {
    std::string label{};
    std::string id{};
    std::string value{};                        // "#ff0000 0%, #0000ff 100%". Left out: from black to white
    bool alpha = false;                         // Its colours can be seen through
    ColorLayout layout = ColorLayout::Square;   // Of the picker for a colour
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// From 2 to 8 colours along a line. By dial each is a place, and so is the plus after them. A press holds one, and turning moves it as far
// as its neighbours. The next press opens a picker for its colour, where it can be taken away as well. A press on the plus adds one in
// the middle of the widest gap, in the colour that is there already
class GradientField final : public Field {
public:
    GradientField(lv_obj_t *parent, GradientFieldOptions options);
    std::string value() const { return gradient::text(_stops, _options.alpha); }
    const std::vector<gradient::Stop> &colors() const { return _stops; }
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    void hold_value(const std::string &text) override;
    int parts() const override { return count() + (count() < gradient::MOST ? 1 : 0); }
    Box stop_box(int stop) const override;
    bool holds() const override { return !on_plus(); }
    bool marks_focus() const override { return false; }
    bool typed_into() const override { return false; }          // It only takes what is pasted
    void activate(int stop) override;
    void turned(int steps) override;
    bool next_part() override;
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return "-add -remove -colors"; }

protected:
    bool can_offer_none() const override { return false; }     // It always has two colours
    std::vector<Piece> pieces(bool) const override { return {}; }
    void change(int part, int steps, int place) override;
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;          // Where the one is that the dial is on
    bool has_note() const override { return true; }
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void paint_after(Painter &) override {}
    bool touch(const Touch &touch) override;
    void tapped(int x, int y) override;
    int stop_radius(int) const override { return LV_RADIUS_CIRCLE; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int count() const { return static_cast<int>(_stops.size()); }
    bool on_plus() const { return stage()->focused() == this && stage()->focused_stop() == count(); }
    Box bar() const;
    int handle() const;                         // Radius
    void replace(std::vector<gradient::Stop> stops, std::vector<int> names);
    void put(std::vector<gradient::Stop> stops, std::vector<int> names);        // From a person: calls back
    void move(int stop, float at);
    void color(int stop, uint32_t rgba);
    bool add(const gradient::Stop &stop);
    bool take_away(int stop);
    void edit(int stop);
    int find(int name) const;                   // Which one is called that now, or -1
    std::string name_of(int stop) const { return "color-" + std::to_string(_names[static_cast<size_t>(stop)]); }
    GradientFieldOptions _options;
    std::vector<gradient::Stop> _stops;
    struct {
        std::vector<gradient::Stop> stops{};
        std::vector<int> names{};
    } _said;                                    // By the app, last: if it goes back to these they are the same ones again
    std::vector<int> _names;                    // Each keeps its number while others come and go
    bool _told = false;                         // The app heard of a change. What is there after that may be what was before: it can say no
    int _next = 1, _grip = -1;
    Ref<Sheet> _sheet;
};
Ref<GradientField> gradient_field(lv_obj_t *parent, GradientFieldOptions options);

} // namespace arx
