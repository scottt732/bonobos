#include "../marquee.hpp"
#include "../motion.hpp"

namespace arx {

Marquee::Marquee(lv_obj_t *parent, MarqueeOptions options) : Moving(parent, 33, "marquee"), _options(std::move(options))
{
    set_width(_options.width);
}

void Marquee::set_text(std::string text)
{
    if (text != _options.text) {
        _options.text = std::move(text);
        _since.reset();
        _gone = 0;
        resize();
    }
}

void Marquee::set_moves(bool moves)
{
    _options.moves = moves;
    step();
}

bool Marquee::is_moving() const
{
    return _options.moves && theme().normal() && bounds().w > 0 && text_width(face(), _options.text) > bounds().w;
}

int64_t Marquee::now() const
{
    return _options.clock ? _options.clock() : static_cast<int64_t>(lv_tick_get());
}

void Marquee::step()
{
    int gone = 0;
    if (!is_moving()) {
        _since.reset();
    } else if (const int64_t at = now(); !_since || at < *_since) {         // LVGL's clock begins again after 49 days
        _since = at;
    } else {
        gone = motion::gone_by(at - *_since, text_width(face(), _options.text), gap(), _options.speed > 0 ? _options.speed : theme().metrics.tiny ? 20 : theme().px(60));
    }
    if (gone != _gone) {
        _gone = gone;
        invalidate();
    }
}

Extent Marquee::measure(int width)
{
    const int own = text_width(face(), _options.text) + 1;
    return {width == NATURAL ? LV_MIN(own, theme().metrics.column()) : width, face().cap + (theme().metrics.tiny ? 4 : theme().px(18))};
}

void Marquee::paint(Painter &p)
{
    const Box all = bounds();
    const uint32_t ink = readable(_options.muted ? theme().colors().muted : theme().colors().background.on, behind());
    if (!is_moving()) {                             // Cut, if it is too long
        p.text(face(), _options.text, all, _options.align, ink);
        return;
    }
    const int words = text_width(face(), _options.text) + 1, next = words - 1 + gap() - _gone;
    p.text(face(), _options.text, {-_gone, 0, words, all.h}, Align::Left, ink);
    if (next < all.w) {
        p.text(face(), _options.text, {next, 0, words, all.h}, Align::Left, ink);
    }
}

Ref<Marquee> marquee(lv_obj_t *parent, MarqueeOptions options)
{
    return make<Marquee>(parent, std::move(options));
}

} // namespace arx
