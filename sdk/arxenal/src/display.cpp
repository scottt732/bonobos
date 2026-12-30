#include "../display.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static int lines_height(const Face &face, size_t lines)
{
    return lines == 0 ? 0 : static_cast<int>(lines - 1) * face.line + face.cap;
}

// --- Badge --------------------------------------------------------------------------------------------------------

Badge::Badge(lv_obj_t *parent, BadgeOptions options) : Component(parent, "badge", {}), _options(std::move(options))
{
}

void Badge::set_text(std::string text)
{
    _options.text = std::move(text);
    resize();
}

Extent badge_size(const Theme &t, const std::string &text)
{
    if (text.empty()) {
        const int size = t.metrics.tiny ? 5 : t.px(16);
        return {size, size};
    }
    const int high = t.fonts.small.cap + (t.metrics.tiny ? 4 : t.px(16));
    return {LV_MAX(high, text_width(t.fonts.small, text) + (t.metrics.tiny ? 6 : t.px(20))), high};
}

void paint_badge(Painter &p, Box box, const BadgeOptions &options, uint32_t behind)
{
    const Theme &t = p.theme;
    if (options.text.empty()) {
        p.disc(box.cx(), box.cy(), box.w / 2 - 1, readable(t.tone(options.tone).color, behind, 3));
        return;
    }
    Look look = control_look(t, options.variant, options.tone, 0, behind);
    look.deep = look.shines = false;
    p.box(box, t.control_radius(box.h), look);
    p.text(t.fonts.small, options.text, box, Align::Center, look.ink);
}

Extent Badge::measure(int)
{
    return badge_size(theme(), _options.text);
}

void Badge::paint(Painter &p)
{
    paint_badge(p, bounds(), _options, behind());
}

Ref<Badge> badge(lv_obj_t *parent, BadgeOptions options)
{
    return make<Badge>(parent, std::move(options));
}

// --- Avatar -------------------------------------------------------------------------------------------------------

std::string initials(const std::string &name)
{
    std::string found;
    int letters = 0;
    bool starts = true;
    for (size_t at = 0; at < name.size() && letters < 2;) {
        const size_t from = at;
        next_letter(name.data(), name.size(), at);
        if (name[from] == ' ') {
            starts = true;
        } else if (starts) {
            found.append(name, from, at - from);
            letters++;
            starts = false;
        }
    }
    return capitals(found);
}

Avatar::Avatar(lv_obj_t *parent, AvatarOptions options) : Component(parent, "avatar", options.name), _options(std::move(options))
{
}

void Avatar::set_picture(const lv_image_dsc_t *picture)
{
    _options.picture = picture;
    invalidate();
}

void Avatar::set_dot(bool dot)
{
    _options.dot = dot;
    invalidate();
}

Extent Avatar::measure(int)
{
    const int size = theme().control(_options.size);
    return {size, size};
}

void paint_avatar(Painter &p, Box box, const AvatarOptions &options, uint32_t behind)
{
    const Theme &theme = p.theme;
    const int radius = theme.skin.control_round >= 60 ? LV_RADIUS_CIRCLE : theme.control_radius(box.h);
    if (options.picture) {
        p.picture(*options.picture, box, radius);
    } else {
        const Look look = avatar_look(theme, options.tone, behind);
        if (look.filled) {
            p.rect(box, radius, look.fill);
        } else {
            p.frame(box, radius, look.line, look.border);
        }
        if (options.icon) {
            p.icon(*options.icon, box.cx(), box.cy(), box.h * 55 / 100, look.ink);
        } else {
            const Face &face = box.h > theme.px(76) ? theme.fonts.title : box.h > theme.px(56) ? theme.fonts.text : theme.fonts.small;
            p.text(face, initials(options.name), box, Align::Center, look.ink);
        }
    }
    if (options.dot) {
        const int size = LV_MAX(2, box.h / 9), at = radius == LV_RADIUS_CIRCLE ? box.h * 85 / 100 : box.h - size;
        p.disc(box.x + at, box.y + at, size + LV_MAX(1, theme.px(3)), behind);
        p.disc(box.x + at, box.y + at, size, readable(theme.colors().success.color, behind, 3));
    }
}

void Avatar::paint(Painter &p)
{
    paint_avatar(p, bounds(), _options, behind());
}

Ref<Avatar> avatar(lv_obj_t *parent, AvatarOptions options)
{
    return make<Avatar>(parent, std::move(options));
}

// --- Card ---------------------------------------------------------------------------------------------------------

static std::string id_from(const std::string &title, const char *otherwise)
{
    const std::string id = make_id(title);
    return id.empty() ? otherwise : id;
}

Card::Card(lv_obj_t *parent, CardOptions options) : Component(parent, options.id.empty() ? id_from(options.title, "card") : options.id, options.title), _options(std::move(options))
{
    _paints_behind = true;
    if (_options.id.empty() && make_id(_options.title).empty()) {
        name(word("card"));
    }
    set_width(FILL);
    set_touchable(static_cast<bool>(_options.on_press));
}

lv_obj_t *Card::content()
{
    if (!_content && obj()) {
        _content = in_a_column(obj(), _options.gap);
        lv_obj_add_event_cb(_content, [](lv_event_t *e) { static_cast<Card *>(lv_event_get_user_data(e))->resize(); }, LV_EVENT_SIZE_CHANGED, this);
        resize();
    }
    return _content;
}

void Card::set_text(std::string text)
{
    _options.text = std::move(text);
    resize();
}

void Card::restyled()
{
    _ground = card_look(theme(), theme().colors().background.color).fill;
}

int Card::head(int width)
{
    const Theme &t = theme();
    const int icon = _options.icon ? t.icon(Size::Medium) + t.words_gap() : 0;
    _lines = _options.text.empty() ? std::vector<std::string>{} : wrap_text(t.fonts.small, _options.text, width - 2 * t.metrics.pad - icon, t.text.message_lines);
    int high = _options.title.empty() ? 0 : t.body().cap;
    if (!_lines.empty()) {
        high += (high ? t.words_gap() : 0) + lines_height(t.fonts.small, _lines.size());
    }
    return _options.icon ? LV_MAX(high, t.icon(Size::Medium)) : high;
}

Extent Card::measure(int width)
{
    const Theme &t = theme();
    const int pad = t.metrics.pad, words = head(width);
    int high = words ? words + 2 * pad : 0;
    if (_content) {
        const int sides = _options.flush ? 0 : pad, top = words ? words + pad + (_options.flush ? pad / 2 : t.words_gap()) : _options.flush ? 0 : pad;
        lv_obj_set_width(_content, width - 2 * sides);
        lv_obj_set_pos(_content, sides, top);
        lv_obj_update_layout(_content);
        high = top + lv_obj_get_height(_content) + (_options.flush ? 0 : pad);
    }
    return {width, LV_MAX(high, 2 * pad) + edge_height(t)};
}

void Card::paint(Painter &p)
{
    const Theme &t = theme();
    Look look = card_look(t, t.colors().background.color);
    if (_options.on_press && (state() & PRESSED)) {
        look.fill = card_pressed(t, look);
        look.pushed = t.skin.surface == Surface::Chunky;
    }
    const Box in = p.box(bounds(), t.card_radius(), look);
    const int pad = t.metrics.pad;
    int left = in.x + pad, top = in.y + pad;
    if (_options.icon) {
        const int size = t.icon(Size::Medium), room = _options.title.empty() || _lines.empty() ? in.h : t.body().cap + 2 * pad;
        p.icon(*_options.icon, left + size / 2, _content ? top + LV_MAX(size, t.body().cap) / 2 : in.y + room / 2, size, readable(t.colors().primary.color, look.fill, 3));
        left += size + t.words_gap();
    }
    const int width = in.right() - pad - left;
    if (!_options.title.empty()) {
        const int high = _options.icon && _lines.empty() ? LV_MAX(t.icon(Size::Medium), t.body().cap) : t.body().cap;
        p.text(t.body(), _options.title, {left, top, width, high}, Align::Left, look.ink);
        top += high + t.words_gap();
    }
    p.lines(t.fonts.small, _lines, {left, top, width, in.h}, Align::Left, readable(t.colors().muted, look.fill));
}

void Card::describe(std::vector<Affordance> &to) const
{
    if (_options.on_press) {
        to.push_back(about(Kind::Action));
    }
}

Result Card::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

Ref<Card> card(lv_obj_t *parent, CardOptions options)
{
    return make_with<Card>(parent, std::move(options));
}

// --- Row ----------------------------------------------------------------------------------------------------------

Row::Row(lv_obj_t *parent, RowOptions options) : Component(parent, options.id, options.label), _options(std::move(options)), _sway(*this, _options.on ? 1 : 0)
{
    set_width(FILL);
    set_touchable(true);
}

void Row::set_value(std::string value)
{
    _options.value = std::move(value);
    resize();
}

void Row::set_detail(std::string detail)
{
    _options.detail = std::move(detail);
    resize();
}

void Row::set_on(bool on)
{
    if (on != _options.on) {
        _options.on = on;
        _sway.go(on ? 1 : 0, theme().quick());
        changed();
    }
}

void Row::activate(int)
{
    if (switches()) {
        set_on(!_options.on);
        call(_options.on_change, _options.on);
    } else {
        call(_options.on_press);
    }
}

static int row_pad(const Theme &theme)
{
    return theme.metrics.tiny ? 2 : theme.px(18);
}

Extent Row::measure(int width)
{
    const Theme &t = theme();
    int room = width - 2 * row_pad(t);
    if (_options.icon || !_options.avatar.empty()) {
        room -= (_options.icon ? t.icon(Size::Medium) : t.control(Size::Small)) + t.words_gap();
    }
    if (_options.trailing != Trailing::None) {
        room -= (_options.trailing == Trailing::Switch ? switch_size(t).w : t.icon(Size::Small)) + t.words_gap();
    }
    // The value beside the name, or all of it below that where the two don't fit. So the name gives way, and nothing of a value is lost
    const int value = _options.value.empty() ? 0 : text_width(t.fonts.small, _options.value) + 1 + t.words_gap();
    const bool below = value && text_width(t.body(), label()) + value > room;
    room = LV_MAX(1, room);
    _value = below ? wrap_text(t.fonts.small, _options.value, room, 20, true) : std::vector<std::string>{};
    const int beside = below ? room : LV_MAX(1, room - value);
    _name = wrap_text(t.body(), label(), beside, 2);
    _lines = _options.detail.empty() || t.metrics.tiny ? std::vector<std::string>{} : wrap_text(t.fonts.small, _options.detail, beside, t.text.detail_lines);
    return {width, LV_MAX(t.control(Size::Medium) + (t.metrics.tiny ? 0 : t.px(4)), words_height() + 2 * t.px(18))};
}

static int below_words(const Theme &t) { return t.metrics.tiny ? 3 : t.px(12); }

int Row::words_height() const
{
    const Theme &t = theme();
    int all = _name.size() > 1 ? lines_height(t.body(), _name.size()) : t.body().cap;
    for (const std::vector<std::string> *lines : {&_value, &_lines}) {
        all += lines->empty() ? 0 : below_words(t) + lines_height(t.fonts.small, lines->size());
    }
    return all;
}

int Row::stop_radius(int) const
{
    return LV_MIN(theme().card_radius(), theme().control_radius(bounds().h));
}

void Row::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const uint32_t under = behind();
    const int pad = row_pad(t), gap = t.words_gap();
    const bool danger = _options.tone == Tone::Danger;
    if (stops() && (state() & PRESSED)) {
        p.rect(bounds(), stop_radius(0), row_pressed(t, under));
    }
    int left = pad, right = bounds().w - pad;
    if (!_options.avatar.empty()) {
        const int size = t.control(Size::Small);
        paint_avatar(p, {left, (bounds().h - size) / 2, size, size}, {.name = _options.avatar, .tone = _options.tone}, under);
        left += size + gap;
    } else if (_options.icon) {
        const int size = t.icon(Size::Medium);
        p.icon(*_options.icon, left + size / 2, bounds().cy(), size, readable(_options.tone == Tone::Neutral ? colors.muted : t.tone(_options.tone).color, under, 3));
        left += size + gap;
    }
    if (_options.trailing == Trailing::Switch) {
        const Extent size = switch_size(t);
        paint_switch(p, {right - size.w, (bounds().h - size.h) / 2, size.w, size.h}, _sway.now(), state() & PRESSED);
        right -= size.w + gap;
    } else if (_options.trailing != Trailing::None) {
        const int size = t.icon(Size::Small);
        const bool check = _options.trailing == Trailing::Check;
        if (!check || _options.on) {
            p.icon(check ? icons::check : icons::chevron_right, right - size / 2, bounds().cy(), size,
                   check ? readable(colors.primary.color, under, 3) : readable(colors.muted, under, 3), check ? 1.4f : 1);
        }
        right -= size + gap / 2;
    }
    const uint32_t ink = danger ? readable(colors.danger.color, under) : colors.background.on;
    int top = (bounds().h - words_height()) / 2, end = right;
    if (!_options.value.empty() && _value.empty()) {
        const int wide = text_width(t.fonts.small, _options.value) + 1;
        p.text(t.fonts.small, _options.value, {right - wide, 0, wide, bounds().h}, Align::Right, readable(colors.muted, under));
        end -= wide + gap;
    }
    p.lines(t.body(), _name, {left, top, end - left, t.body().cap}, Align::Left, ink);
    top += _name.size() > 1 ? lines_height(t.body(), _name.size()) : t.body().cap;
    for (const std::vector<std::string> *lines : {&_value, &_lines}) {
        if (!lines->empty()) {
            top += below_words(t);
            p.lines(t.fonts.small, *lines, {left, top, end - left, bounds().h}, Align::Left, readable(colors.muted, under));
            top += lines_height(t.fonts.small, lines->size());
        }
    }

    // The line to the row below, unless the focus is there
    const uint32_t at = lv_obj_get_index(obj()) + 1;
    lv_obj_t *next = at < lv_obj_get_child_count(lv_obj_get_parent(obj())) ? lv_obj_get_child(lv_obj_get_parent(obj()), static_cast<int32_t>(at)) : nullptr;
    if (next && Component::of(next) && Component::of(next)->part() == Part::Row && !t.metrics.tiny && focused_stop() < 0) {
        p.rect({left, bounds().h - 1, bounds().w - pad - left, 1}, 0, dividing_line(t, under));
    }
}

void Row::describe(std::vector<Affordance> &to) const
{
    if (!stops()) {
        return;
    }
    Affordance one = about(switches() ? Kind::Toggle : Kind::Action);
    one.on = _options.on;
    to.push_back(std::move(one));
}

Result Row::perform(const std::string &, const Operation &operation)
{
    if (!switches()) {
        const Result can = press_only(operation);
        if (can == Result::Done) {
            activate(0);
        }
        return can;
    }
    bool on = false;
    const Result can = switch_only(operation, on);
    if (can == Result::Done && on != _options.on) {
        activate(0);
    }
    return can;
}

Ref<Row> row(lv_obj_t *parent, RowOptions options)
{
    return make_with<Row>(parent, std::move(options));
}

// --- Section and Divider ------------------------------------------------------------------------------------------

Section::Section(lv_obj_t *parent, std::string label, std::string value) : Component(parent, "section", std::move(label)), _value(std::move(value))
{
    set_width(FILL);
}

void Section::set_value(std::string value)
{
    _value = std::move(value);
    invalidate();
}

Extent Section::measure(int width)
{
    return {width, theme().fonts.small.cap + (theme().metrics.tiny ? 4 : theme().px(26))};
}

void Section::paint(Painter &p)
{
    const Theme &t = theme();
    const uint32_t color = readable(t.colors().muted, behind());
    const int pad = row_pad(t), high = t.fonts.small.cap, top = bounds().h - high - (t.metrics.tiny ? 1 : t.px(6));
    const int wide = _value.empty() ? 0 : text_width(t.fonts.small, _value);
    p.text(t.fonts.small, t.skin.capitals ? capitals(label()) : label(), {pad, top, bounds().w - 2 * pad - wide - (wide ? t.words_gap() : 0), high}, Align::Left, color);
    p.text(t.fonts.small, _value, {bounds().w - pad - wide, top, wide, high}, Align::Left, color);
}

Ref<Section> section(lv_obj_t *parent, std::string label, std::string value)
{
    return make<Section>(parent, std::move(label), std::move(value));
}

Divider::Divider(lv_obj_t *parent, std::string label) : Component(parent, "divider", std::move(label))
{
    set_width(FILL);
}

Extent Divider::measure(int width)
{
    return {width, theme().metrics.tiny ? 5 : label().empty() ? theme().px(10) : theme().fonts.small.cap + theme().px(12)};
}

void Divider::paint(Painter &p)
{
    const Theme &t = theme();
    const uint32_t color = t.colors().outline;
    const int high = LV_MAX(1, t.skin.surface == Surface::Hairline ? 1 : t.px(2)), y = bounds().cy() - high / 2;
    const int words = label().empty() || t.metrics.tiny ? 0 : text_width(t.fonts.small, t.skin.capitals ? capitals(label()) : label()) + 2 * t.words_gap(), half = (bounds().w - words) / 2;
    p.rect({0, y, words ? half : bounds().w, high}, 0, color);
    if (words) {
        p.rect({bounds().w - half, y, half, high}, 0, color);
        p.text(t.fonts.small, label(), {half, 0, words, bounds().h}, Align::Center, readable(t.colors().muted, behind()));
    }
}

Ref<Divider> divider(lv_obj_t *parent, std::string label)
{
    return make<Divider>(parent, std::move(label));
}

// --- Text ---------------------------------------------------------------------------------------------------------

Text::Text(lv_obj_t *parent, TextOptions options) : Component(parent, "text", {}), _options(std::move(options))
{
    set_width(_options.width);
}

void Text::set_text(std::string text)
{
    if (text != _options.text) {
        _options.text = std::move(text);
        resize();
    }
}

void Text::set_max_lines(int lines)
{
    _options.max_lines = lines;
    resize();
}

Extent Text::measure(int width)
{
    if (width == NATURAL) {
        width = LV_MIN(text_width(face(), _options.text) + 1, theme().metrics.column());
    }
    _lines = wrap_text(face(), _options.text, width, _options.max_lines ? _options.max_lines : 1000);
    return {width, lines_height(face(), _lines.size()) + face().cap * 3 / 4 + 1};
}

void Text::paint(Painter &p)
{
    const uint32_t color = _options.muted ? readable(theme().colors().muted, behind()) : theme().colors().background.on;
    p.lines(face(), _lines, {0, face().cap / 4, bounds().w, bounds().h}, _options.align, color);
}

Ref<Text> text(lv_obj_t *parent, TextOptions options)
{
    return make<Text>(parent, std::move(options));
}

// --- Alert --------------------------------------------------------------------------------------------------------

const Icon &icon_of(Tone tone)
{
    switch (tone) {
    case Tone::Success: return icons::check;
    case Tone::Warning:
    case Tone::Danger: return icons::warning;
    default: return icons::info;
    }
}

static std::string closes(const std::string &title)
{
    return title.empty() ? word("close") : word("close_it", {{"title", title}});
}

Alert::Alert(lv_obj_t *parent, AlertOptions options)
    : Component(parent, options.id.empty() ? make_id("close " + options.title) : options.id, closes(options.title)), _options(std::move(options))
{
    set_width(FILL);
    set_touchable(_options.can_close);
}

void Alert::set(std::string title, std::string text)
{
    if (title == _options.title && text == _options.text) {
        return;
    }
    _options.title = std::move(title);
    _options.text = std::move(text);
    name(closes(_options.title));
    resize();
    if (std::exchange(_closed, false)) {
        set_hidden(false);
    }
    changed();
}

Extent Alert::measure(int width)
{
    const Theme &t = theme();
    const int pad = t.metrics.pad * 8 / 10, icon = t.icon(Size::Medium) + t.words_gap(), close = _options.can_close ? t.control(Size::Small) - pad / 2 : 0;
    _lines = _options.text.empty() ? std::vector<std::string>{} : wrap_text(t.fonts.small, _options.text, width - 2 * pad - icon - close, t.text.message_lines);
    const int words = (_options.title.empty() ? 0 : t.body().cap + (_lines.empty() ? 0 : t.px(14))) + lines_height(t.fonts.small, _lines.size());
    return {width, LV_MAX(LV_MAX(words, t.icon(Size::Medium)) + 2 * pad, _options.can_close ? t.control(Size::Small) : 0)};
}

Box Alert::stop_box(int) const
{
    const int size = theme().control(Size::Small);
    return {bounds().w - size, 0, size, size};
}

void Alert::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int pad = t.metrics.pad * 8 / 10, radius = LV_MIN(t.card_radius(), bounds().h / 2);
    const Look look = alert_look(t, _options.tone, behind());
    if (look.filled) {
        p.rect(bounds(), radius, look.fill);
    } else {
        p.frame(bounds(), radius, look.line, look.border);
    }
    const int size = t.icon(Size::Medium), left = pad + size + t.words_gap();
    const int words = (_options.title.empty() ? 0 : t.body().cap + (_lines.empty() ? 0 : t.px(14))) + lines_height(t.fonts.small, _lines.size());
    int top = (bounds().h - words) / 2;
    const Face &first = _options.title.empty() ? t.fonts.small : t.body();
    p.icon(_options.icon ? *_options.icon : icon_of(_options.tone), pad + size / 2, _lines.empty() ? bounds().cy() : top + first.cap / 2, size, look.ink, 1.2f);
    const int width = bounds().w - left - pad - (_options.can_close ? t.control(Size::Small) - pad / 2 : 0);
    if (!_options.title.empty()) {
        p.text(t.body(), _options.title, {left, top, width, t.body().cap}, Align::Left, readable(colors.background.on, look.fill));
        top += t.body().cap + t.px(14);
    }
    p.lines(t.fonts.small, _lines, {left, top, width, bounds().h}, Align::Left, alert_text(t, look));
    if (_options.can_close) {
        const Box box = stop_box(0);
        p.icon(icons::cross, box.cx(), box.cy(), t.icon(Size::Small) * 8 / 10, readable(colors.muted, look.fill));
    }
}

void Alert::activate(int)
{
    const Ref<Alert> self(this);
    call(_options.on_close);
    if (self) {
        _closed = true;
        set_hidden(true);
    }
}

void Alert::describe(std::vector<Affordance> &to) const
{
    if (_options.can_close) {
        to.push_back(about(Kind::Action));
    }
}

Result Alert::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

Ref<Alert> alert(lv_obj_t *parent, AlertOptions options)
{
    return make_with<Alert>(parent, std::move(options));
}

// --- Empty --------------------------------------------------------------------------------------------------------

Empty::Empty(lv_obj_t *parent, EmptyOptions options) : Component(parent, options.action.empty() ? "empty" : make_id(options.action), options.action), _options(std::move(options))
{
    set_width(FILL);
    set_touchable(!_options.action.empty());
}

Box Empty::stop_box(int) const
{
    const Theme &t = theme();
    const int high = t.control(Size::Medium), wide = LV_MIN(bounds().w, text_width(t.body(), _options.action) + (t.metrics.tiny ? 8 : high));
    return {(bounds().w - wide) / 2, bounds().h - high - edge_height(t), wide, high + edge_height(t)};
}

void Empty::tapped(int x, int y)
{
    if (stops() && stop_box(0).contains(x, y)) {
        Component::tapped(x, y);
    } else {
        stage()->tapped_beside();
    }
}

void Empty::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        to.push_back(about(Kind::Action));
    }
}

Result Empty::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

std::string Empty::reads() const
{
    return sentences({_options.title, _options.text});
}

Extent Empty::measure(int width)
{
    const Theme &t = theme();
    _lines = _options.text.empty() ? std::vector<std::string>{} : wrap_text(t.fonts.small, _options.text, width * 9 / 10, 4);
    const int gap = t.metrics.tiny ? 4 : t.px(22);
    return {width, (_options.icon ? t.control(Size::Large) + gap : 0) + t.fonts.title.cap + (_lines.empty() ? 0 : gap + lines_height(t.fonts.small, _lines.size())) + gap / 2 + (_options.action.empty() ? 0 : gap + t.control(Size::Medium) + edge_height(t))};
}

void Empty::paint(Painter &p)
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 4 : t.px(22), w = bounds().w;
    int top = 0;
    if (_options.icon) {
        const int size = t.control(Size::Large);
        paint_avatar(p, {(w - size) / 2, 0, size, size}, {.icon = _options.icon, .tone = Tone::Neutral}, behind());
        top += size + gap;
    }
    p.text(t.fonts.title, _options.title, {0, top, w, t.fonts.title.cap}, Align::Center, t.colors().background.on);
    top += t.fonts.title.cap + gap;
    p.lines(t.fonts.small, _lines, {0, top, w, bounds().h}, Align::Center, readable(t.colors().muted, behind()));
    if (stops()) {
        const Look look = control_look(t, Variant::Solid, Tone::Primary, state(), behind());
        const Box face = p.box(stop_box(0), stop_radius(0), look);
        p.text(t.body(), _options.action, face, Align::Center, look.ink);
    }
}

Ref<Empty> empty(lv_obj_t *parent, EmptyOptions options)
{
    return make<Empty>(parent, std::move(options));
}

// --- Timeline -----------------------------------------------------------------------------------------------------

Timeline::Timeline(lv_obj_t *parent, std::vector<Moment> moments) : Component(parent, "timeline", {}), _moments(std::move(moments))
{
    set_width(FILL);
}

void Timeline::set(std::vector<Moment> moments)
{
    _moments = std::move(moments);
    resize();
}

static int moment_height(const Theme &theme, const Moment &moment)
{
    return theme.body().cap + (moment.detail.empty() || theme.metrics.tiny ? 0 : theme.px(12) + theme.fonts.small.cap) + (theme.metrics.tiny ? 5 : theme.px(32));
}

Extent Timeline::measure(int width)
{
    int high = 0;
    for (const Moment &moment : _moments) {
        high += moment_height(theme(), moment);
    }
    return {width, high};
}

void Timeline::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int dot = t.metrics.tiny ? 2 : t.px(8), x = dot + row_pad(t) / 2, left = x + dot + t.words_gap(), stroke = LV_MAX(1, t.stroke());
    int top = t.metrics.tiny ? 0 : t.px(6);
    for (size_t i = 0; i < _moments.size(); i++) {
        const Moment &moment = _moments[i];
        const int high = moment_height(t, moment), cy = top + t.body().cap / 2;
        if (i + 1 < _moments.size()) {
            p.rect({x - stroke / 2, cy + dot + t.px(4), stroke, high - 2 * dot - 2 * t.px(4)}, 0, readable(colors.outline, behind(), 1.5f));
        }
        const uint32_t color = readable(t.tone(moment.tone).color, behind(), 3);
        if (moment.done) {
            p.disc(x, cy, dot, color);
        } else {
            p.circle(x, cy, dot, stroke, readable(colors.muted, behind(), 3));
        }
        const int wide = moment.time.empty() ? 0 : text_width(t.fonts.small, moment.time);
        const int right = bounds().w - row_pad(t);
        p.text(t.fonts.small, moment.time, {right - wide, top, wide, t.body().cap}, Align::Right, readable(colors.muted, behind()));
        p.text(t.body(), moment.title, {left, top, right - left - wide - (wide ? t.words_gap() : 0), t.body().cap}, Align::Left,
               moment.done ? colors.background.on : readable(colors.muted, behind()));
        if (!t.metrics.tiny) {
            p.text(t.fonts.small, moment.detail, {left, top + t.body().cap + t.px(12), right - left, t.fonts.small.cap}, Align::Left, readable(colors.muted, behind()));
        }
        top += high;
    }
}

Ref<Timeline> timeline(lv_obj_t *parent, std::vector<Moment> moments)
{
    return make<Timeline>(parent, std::move(moments));
}

// --- Steps --------------------------------------------------------------------------------------------------------

Steps::Steps(lv_obj_t *parent, std::vector<std::string> steps, int now) : Component(parent, "steps", {}), _steps(std::move(steps)), _now(now)
{
    set_width(FILL);
}

void Steps::set(int now)
{
    _now = LV_CLAMP(0, now, static_cast<int>(_steps.size()));
    invalidate();
}

Extent Steps::measure(int width)
{
    const int size = theme().metrics.tiny ? 11 : theme().px(40);
    return {width, size + (theme().metrics.tiny ? 3 : theme().px(18)) + theme().fonts.small.cap + 4};
}

void Steps::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int count = static_cast<int>(_steps.size()), size = t.metrics.tiny ? 11 : t.px(40);
    if (count == 0) {
        return;
    }
    const int each = bounds().w / count, gap = t.metrics.tiny ? 2 : t.px(8), stroke = t.metrics.tiny ? 1 : LV_MAX(2, t.stroke());
    const uint32_t under = behind();
    for (int i = 0; i < count; i++) {
        const int cx = each * i + each / 2;
        const Box box = {cx - size / 2, 0, size, size};
        const int radius = t.control_radius(size);
        const bool done = i < _now, here = i == _now;
        if (i + 1 < count) {
            p.rect({box.right() + gap, size / 2 - stroke / 2, each - size - 2 * gap, stroke}, 0, done ? readable(colors.primary.color, under, 3) : readable(colors.outline, under, 1.5f));
        }
        if (done || here) {
            p.rect(box, radius, colors.primary.color);
        } else {
            p.frame(box, radius, readable(colors.outline, under, 3), stroke);
        }
        const uint32_t ink = done || here ? readable(colors.primary.on, colors.primary.color) : readable(colors.muted, under);
        if (done) {
            p.icon(icons::check, box.cx(), box.cy(), size * 6 / 10, ink, 1.4f);
        } else {
            p.text(t.fonts.small, std::to_string(i + 1), box, Align::Center, ink);
        }
        if (here || (t.metrics.width >= 400 && text_width(t.fonts.small, _steps[static_cast<size_t>(i)]) <= each - 4)) {
            const int wide = LV_MIN(bounds().w, text_width(t.fonts.small, _steps[static_cast<size_t>(i)]) + 2), left = LV_CLAMP(0, cx - wide / 2, bounds().w - wide);
            p.text(t.fonts.small, _steps[static_cast<size_t>(i)], {left, bounds().h - t.fonts.small.cap - 4, wide, t.fonts.small.cap}, Align::Center,
                   here ? colors.background.on : readable(colors.muted, under));
        }
    }
}

Ref<Steps> steps(lv_obj_t *parent, std::vector<std::string> names, int now)
{
    return make<Steps>(parent, std::move(names), now);
}

// --- Breadcrumb ---------------------------------------------------------------------------------------------------

Breadcrumb::Breadcrumb(lv_obj_t *parent, std::string label, std::vector<Choice> path, std::function<void(int)> on_change)
    : Choosing(parent, {}, std::move(label), std::move(path), -1, std::move(on_change))
{
}

Extent Breadcrumb::measure(int width)
{
    const Theme &t = theme();
    const int most = width == NATURAL ? t.metrics.column() : width, high = t.control(Size::Small);
    const int pad = t.metrics.tiny ? 2 : t.px(8), arrow = t.icon(Size::Small) * 7 / 10;
    _parts.assign(choices().size(), {});
    // From the end, as many as fit
    int used = 0;
    size_t first = choices().size();
    while (first > 0) {
        const Choice &choice = choices()[first - 1];
        const int wide = (choice.icon ? t.icon(Size::Small) : text_width(t.fonts.small, choice.label)) + 2 * pad;
        const int with = used + wide + (used ? arrow : 0);
        if (with > most && used) {
            break;
        }
        _parts[--first].w = LV_MIN(wide, most);
        used = with;
    }
    int left = width == NATURAL ? 0 : (width - used) / 2;
    for (size_t i = first; i < _parts.size(); i++) {
        _parts[i] = {left, 0, _parts[i].w, high};
        left += _parts[i].w + arrow;
    }
    return {width == NATURAL ? used : width, high};
}

Box Breadcrumb::stop_box(int stop) const
{
    return static_cast<size_t>(stop) < _parts.size() ? _parts[static_cast<size_t>(stop)] : Box{};
}

void Breadcrumb::paint(Painter &p)
{
    const Theme &t = theme();
    const int arrow = t.icon(Size::Small) * 7 / 10, pad = t.metrics.tiny ? 2 : t.px(8);
    for (size_t i = 0; i < _parts.size(); i++) {
        const Box box = _parts[i];
        if (box.w == 0) {
            continue;
        }
        const Choice &choice = choices()[i];
        const bool here = i + 1 == _parts.size();
        const uint32_t color = here ? t.colors().background.on : readable(pressed_stop() == static_cast<int>(i) && (state() & PRESSED) ? t.colors().primary.color : t.colors().muted, behind());
        if (choice.icon) {
            p.icon(*choice.icon, box.cx(), box.cy(), t.icon(Size::Small), color);
        } else {
            p.text(t.fonts.small, choice.label, box.inset(pad, 0), Align::Center, color);
        }
        if (!here) {
            p.icon(icons::chevron_right, box.right() + arrow / 2, box.cy(), arrow, readable(t.colors().muted, behind(), 3));
        }
    }
}

Ref<Breadcrumb> breadcrumb(lv_obj_t *parent, std::string label, std::vector<Choice> path, std::function<void(int)> on_change)
{
    return make<Breadcrumb>(parent, std::move(label), std::move(path), std::move(on_change));
}

// --- Table --------------------------------------------------------------------------------------------------------

Table::Table(lv_obj_t *parent, TableOptions options) : Component(parent, "table", {}), _options(std::move(options))
{
    set_width(_options.width);
}

void Table::set_rows(std::vector<std::vector<std::string>> rows)
{
    _options.rows = std::move(rows);
    resize();
}

static int table_row(const Theme &theme)
{
    return theme.fonts.small.cap + (theme.metrics.tiny ? 5 : theme.px(28));
}

Extent Table::measure(int width)
{
    const Theme &t = theme();
    const Face &face = t.fonts.small;
    const int pad = t.metrics.tiny ? 3 : t.px(14);
    size_t count = _options.head.size();
    for (const auto &row : _options.rows) {
        count = LV_MAX(count, row.size());
    }
    _columns.assign(count, 0);
    const auto look = [&](const std::vector<std::string> &row, bool head) {
        for (size_t i = 0; i < row.size(); i++) {
            _columns[i] = LV_MAX(_columns[i], text_width(face, head && t.skin.capitals ? capitals(row[i]) : row[i]) + 2 * pad);
        }
    };
    look(_options.head, true);
    for (const auto &row : _options.rows) {
        look(row, false);
    }
    int wanted = 0;
    for (const int column : _columns) {
        wanted += column;
    }
    const int have = width == NATURAL ? LV_MIN(wanted, t.metrics.column()) : width;
    // The widest column gives up space, and all share what is left over
    for (int over = wanted - have; over > 0;) {
        const auto widest = std::max_element(_columns.begin(), _columns.end());
        const int less = LV_MIN(over, LV_MAX(1, over / 4));
        *widest -= less;
        over -= less;
    }
    if (wanted < have && count) {
        const int more = (have - wanted) / static_cast<int>(count);
        for (int &column : _columns) {
            column += more;
        }
    }
    return {have, table_row(t) * static_cast<int>(_options.rows.size() + (_options.head.empty() ? 0 : 1))};
}

void Table::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const int high = table_row(t), pad = t.metrics.tiny ? 3 : t.px(14);
    const bool lines = t.skin.surface != Surface::Flat && t.skin.surface != Surface::Chunky;
    int top = 0;
    const auto draw = [&](const std::vector<std::string> &row, uint32_t color, bool head) {
        int left = 0;
        for (size_t i = 0; i < _columns.size(); i++) {
            if (i < row.size()) {
                const Align align = i < _options.align.size() ? _options.align[i] : Align::Left;
                p.text(t.fonts.small, head && t.skin.capitals ? capitals(row[i]) : row[i], {left + pad, top, _columns[i] - 2 * pad, high}, align, color);
            }
            left += _columns[i];
        }
        top += high;
    };
    if (!_options.head.empty()) {
        draw(_options.head, readable(colors.muted, behind()), true);
        p.rect({0, top - LV_MAX(1, t.px(2)), bounds().w, LV_MAX(1, t.px(2))}, 0, colors.outline);
    }
    for (size_t i = 0; i < _options.rows.size(); i++) {
        if (i % 2 == 0 && !lines) {
            p.rect({0, top, bounds().w, high}, LV_MIN(t.card_radius(), t.px(12)), colors.surface.color == behind() ? colors.raised.color : colors.surface.color);
        } else if (lines && i + 1 < _options.rows.size() && !t.metrics.tiny) {
            p.rect({0, top + high - 1, bounds().w, 1}, 0, dividing_line(t, behind()));
        }
        draw(_options.rows[i], colors.background.on, false);
    }
}

Ref<Table> table(lv_obj_t *parent, TableOptions options)
{
    return make<Table>(parent, std::move(options));
}

} // namespace arx
