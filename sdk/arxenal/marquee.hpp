#pragma once

#include "values.hpp"
#include "when.hpp"

namespace arx {

struct MarqueeOptions {
    std::string text{};
    bool muted = false;
    bool title = false;                         // In the size of titles
    Align align = Align::Left;                  // While it fits
    int speed = 0;                              // Pixels in a second. 0: 60 on a 466 pixel screen, and 20 on a tiny one
    bool moves = true;                          // Off: it stands still, such as while somebody has stopped it
    Clock clock{};                              // Milliseconds. Left out: LVGL's
    int width = FILL;
};

// One line of words. If they are longer than their place they go by, rest, and go by again. If they fit, or the system or the skin wants less motion, they stand still, and are cut then. Who doesn't see them hears all of them at once.
// Nothing follows from where they are: it calls nobody, and others hear nothing of it
class Marquee final : public Moving {
public:
    Marquee(lv_obj_t *parent, MarqueeOptions options);
    void set_text(std::string text);            // Begins at its beginning
    void set_moves(bool moves);
    bool is_moving() const;                     // It has to, and may
    int gone() const { return _gone; }          // So many pixels to the left
    std::string reads() const override { return _options.text; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void step() override;
    int reach() const override { return 0; }

private:
    const Face &face() const { return theme().metrics.tiny ? theme().fonts.small : _options.title ? theme().fonts.title : theme().fonts.text; }
    int gap() const { return theme().metrics.tiny ? 12 : theme().px(60); }
    int64_t now() const;
    MarqueeOptions _options;
    std::optional<int64_t> _since{};            // When it began. Nothing while it stands still
    int _gone = 0;
};
Ref<Marquee> marquee(lv_obj_t *parent, MarqueeOptions options);

} // namespace arx
