#include "../shares.hpp"
#include "../sizes.hpp"

#include <cmath>

namespace arx {

// --- Shares -------------------------------------------------------------------------------------------------------

Shares::Shares(lv_obj_t *parent, const char *name, SharesOptions options, bool ring) : Component(parent, make_id(options.label).empty() ? name : "", options.label), _options(std::move(options)), _ring(ring)
{
    give_ids(_options.shares);
    set_width(_options.width);
}

void Shares::set_shares(std::vector<Share> shares)
{
    give_ids(shares);
    _options.shares = std::move(shares);
    resize();
}

// What isn't a number, or less than nothing, has no part of it
static float part_of(const Share &one)
{
    return std::isfinite(one.value) && one.value > 0 ? one.value : 0;
}

float Shares::sum() const
{
    float all = 0;
    for (const Share &one : _options.shares) {
        all += part_of(one);
    }
    return all;
}

std::string Shares::percent(float value) const
{
    const float all = whole();
    return number_text(all > 0 ? static_cast<float>(static_cast<double>(value) * 100 / static_cast<double>(all)) : 0, 1, "%");
}

std::string Shares::reads() const
{
    std::vector<std::string> all;
    for (const Share &one : _options.shares) {
        all.push_back(word("name_and_value", {{"name", one.label}, {"value", text(part_of(one))}}));
        all.push_back(percent(part_of(one)));
    }
    const std::string says = all.empty() ? word("no_points") : joined(all);
    return label().empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

// The tones, and after them the same ones paler
uint32_t Shares::color(size_t index) const
{
    return share_color(theme(), static_cast<int>(index % SHARE_COLORS), behind());
}

int Shares::head() const
{
    return label().empty() || _ring ? 0 : sizes::HEAD.of(theme());
}

int Shares::picture(int width) const
{
    const Theme &t = theme();
    return !_ring ? sizes::USAGE_BAR.of(t) : LV_MIN(_options.size ? _options.size : sizes::DONUT.of(t), width);
}

static int legend_row(const Theme &theme)
{
    return theme.fonts.small.cap + (theme.metrics.tiny ? 3 : theme.px(16));
}

static int legend_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 3 : theme.px(16);
}

Extent Shares::measure(int width)
{
    const Theme &t = theme();
    width = width == NATURAL ? _ring && !_options.legend ? picture(t.metrics.column()) : t.metrics.column() : width;
    return {width, head() + picture(width) + (_options.legend && !_options.shares.empty() ? legend_gap(t) + static_cast<int>(_options.shares.size()) * legend_row(t) : 0)};
}

// With one bit every other part is left empty between its edges
void Shares::paint_ring(Painter &p, Box box) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int cx = box.cx(), cy = box.cy(), radius = box.w / 2 - 1, width = LV_MAX(3, box.w * 13 / 100);
    if (bit) {
        p.circle(cx, cy, radius, 1, 0xFFFFFF), p.circle(cx, cy, radius - width + 1, 1, 0xFFFFFF);
    } else {
        p.arc(cx, cy, radius, width, 0, 360, t.skin.track == Track::Thin ? t.colors().outline : t.colors().raised.color, false);
    }
    const float all = whole();
    float from = 0;
    for (size_t i = 0; i < _options.shares.size() && all > 0; i++) {
        const float sweep = part_of(_options.shares[i]) / all * 360, gap = sweep < 360 ? LV_MIN(tiny ? 6.0f : 2.0f, sweep / 2) : 0;
        if (sweep > 0 && (!bit || i % 2 == 0)) {
            p.arc(cx, cy, radius, width, from, from + sweep - gap, color(i), false);
        }
        from += sweep;
        if (bit && sweep > 0) {
            const float out = static_cast<float>(radius), in = static_cast<float>(radius - width);
            p.line(circle_x(cx, out, from), circle_y(cy, out, from), circle_x(cx, in, from), circle_y(cy, in, from), 1, 0xFFFFFF, false);
        }
    }
    const int room = (radius - width) * 17 / 10;
    const Face &small = t.fonts.small, *face = tiny ? &small : &t.fonts.title;
    std::string words = text(sum());
    words = text_width(small, words) > room ? number_text(sum(), _options.step) : words;      // The legend has the unit
    for (const Face *smaller : {&t.fonts.text, &small}) {
        face = text_width(*face, words) > room ? smaller : face;
    }
    const bool named = !label().empty() && !tiny && box.w >= t.px(130);
    const int gap = t.px(12), high = face->cap + (named ? gap + small.cap : 0), above = cy - high / 2;
    p.text(*face, words, {cx - room / 2, above, room, face->cap}, Align::Center, readable(t.colors().background.on, behind()));
    if (named) {
        p.text(small, t.skin.capitals ? capitals(label()) : label(), {cx - room * 9 / 20, above + face->cap + gap, room * 9 / 10, small.cap}, Align::Center, readable(t.colors().muted, behind()));
    }
}

void Shares::paint_bar(Painter &p, Box bar) const
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const int radius = LV_MIN(t.control_radius(bar.h), t.px(8)), gap = tiny ? 1 : t.px(3);
    if (bit) {
        p.frame(bar, 0, 0xFFFFFF, 1);
    } else {
        p.rect(bar, radius, t.skin.track == Track::Thin ? t.colors().outline : t.colors().raised.color);
    }
    const float all = whole();
    float from = 0;
    for (size_t i = 0; i < _options.shares.size() && all > 0; i++) {
        const int a = to_whole(from / all * static_cast<float>(bar.w));
        from += part_of(_options.shares[i]);
        const int b = to_whole(from / all * static_cast<float>(bar.w));
        if (b > a && (!bit || i % 2 == 0)) {
            p.rect({a, bar.y, LV_MAX(1, b - a - (b < bar.w ? gap : 0)), bar.h}, LV_MIN(radius, t.px(4)), color(i));
        } else if (b > a) {
            p.rect({b - 1, bar.y, 1, bar.h}, 0, 0xFFFFFF);
        }
    }
}

void Shares::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const uint32_t ink = readable(t.colors().background.on, behind()), muted = readable(t.colors().muted, behind());
    const int size = picture(bounds().w);
    if (_ring) {
        paint_ring(p, {(bounds().w - size) / 2, 0, size, size});
    } else {
        if (head()) {
            const std::string words = _options.total > sum() ? word("amount_of", {{"amount", number_text(sum(), _options.step)}, {"all", text(_options.total)}}) : text(sum());
            const int wide = LV_MIN(text_width(t.body(), words) + 1, bounds().w * 7 / 10);
            p.text(t.body(), words, {bounds().w - wide, 0, wide, head()}, Align::Right, ink);
            p.text(t.body(), label(), {0, 0, bounds().w - wide - t.metrics.gap, head()}, Align::Left, ink);
        }
        paint_bar(p, {0, head(), bounds().w, size});
    }
    if (!_options.legend) {
        return;
    }
    int top = head() + size + legend_gap(t);
    const Face &small = t.fonts.small;
    const int row = legend_row(t), mark = tiny ? 5 : t.px(14), last = tiny ? 0 : text_width(small, "100%") + t.px(14);
    for (size_t i = 0; i < _options.shares.size(); i++) {
        const Share &one = _options.shares[i];
        const Box box = {0, top + (row - mark) / 2, mark, mark};
        if (bit && i % 2) {
            p.frame(box, 0, 0xFFFFFF, 1);
        } else {
            p.rect(box, t.control_radius(mark), color(i));
        }
        const std::string value = text(part_of(one));
        const int wide = LV_MIN(text_width(small, value) + 1, bounds().w / 2), left = mark + (tiny ? 3 : t.px(10));
        p.text(small, percent(part_of(one)), {bounds().w - last, top, last, row}, Align::Right, muted);
        p.text(small, value, {bounds().w - last - wide, top, wide, row}, Align::Right, ink);
        p.text(small, one.label, {left, top, bounds().w - last - wide - left - (tiny ? 2 : t.px(10)), row}, Align::Left, ink);
        top += row;
    }
}

Ref<Donut> donut(lv_obj_t *parent, SharesOptions options)
{
    return make<Donut>(parent, std::move(options));
}

Ref<UsageBar> usage_bar(lv_obj_t *parent, SharesOptions options)
{
    return make<UsageBar>(parent, std::move(options));
}

// --- StatusDot ----------------------------------------------------------------------------------------------------

StatusDot::StatusDot(lv_obj_t *parent, StatusDotOptions options) : Component(parent, "status", {}), _options(std::move(options))
{
}

void StatusDot::set(std::string text, Tone tone, bool hollow)
{
    _options.text = std::move(text);
    _options.tone = tone;
    _options.hollow = hollow;
    resize();
}

Extent StatusDot::measure(int)
{
    const Theme &t = theme();
    const int dot = sizes::STATUS_DOT.of(t), gap = t.metrics.tiny ? 3 : t.px(10);
    return {LV_MIN(dot + (_options.text.empty() ? 0 : gap + text_width(t.body(), _options.text) + 1), t.metrics.column()), LV_MAX(dot, static_cast<int>(t.body().cap)) + 2};
}

void StatusDot::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int dot = sizes::STATUS_DOT.of(t), left = dot + (tiny ? 3 : t.px(10));
    const uint32_t color = t.skin.one_bit() ? 0xFFFFFF : readable(tone_color(t, _options.tone), behind(), 3);
    if (_options.hollow) {
        p.circle(dot / 2, bounds().h / 2, dot / 2, tiny ? 1 : t.px(3), color);
    } else {
        p.disc(dot / 2, bounds().h / 2, dot / 2, color);
    }
    p.text(t.body(), _options.text, {left, 0, bounds().w - left, bounds().h}, Align::Left, readable(t.colors().background.on, behind()));
}

Ref<StatusDot> status_dot(lv_obj_t *parent, StatusDotOptions options)
{
    return make<StatusDot>(parent, std::move(options));
}

} // namespace arx
