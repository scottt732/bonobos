#include "../overlay.hpp"

#include <cmath>

namespace kit {

static int words_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 4 : theme.px(14);
}

// --- Overlay ------------------------------------------------------------------------------------------------------

Overlay::Overlay(Stage &stage, const std::string &id, const std::string &owner, bool can_leave)
    : Component(stage.root(), id, {}), _can_leave(can_leave), _enter(*this, 0)
{
    lv_obj_add_flag(obj(), LV_OBJ_FLAG_FLOATING);
    lv_obj_set_pos(obj(), 0, 0);
    lv_obj_set_size(obj(), theme().metrics.width, theme().metrics.height);
    set_touchable(true);
    // Before anything is put in here, so that it belongs to this
    _key = stage.open_scope(obj(), id, owner, [this] {
        if (_can_leave) {
            close();
        }
    });
}

void Overlay::close()
{
    if (_closing || !obj() || !stage()) {
        return;
    }
    _closing = true;
    stage()->close_scope(_key);
    lv_obj_add_flag(obj(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(obj());         // What closed it may be inside it
    call(_closed);
}

void Overlay::place(lv_obj_t *panel, lv_align_t align, int y)
{
    _panel = panel;
    _align = align;
    _y = y;
    if (const uint32_t ms = theme().normal()) {
        _enter.jump(1);
        _enter.go(0, ms, theme().skin.motion.springy);
    } else {
        _enter.jump(0);
    }
}

void Overlay::animated(const Tween &)
{
    if (_panel) {
        lv_obj_align(_panel, _align, 0, _y + static_cast<int>(lroundf(_enter.now() * static_cast<float>(theme().px(36)))));
    }
}

void Overlay::paint(Painter &p)
{
    if (_opaque || theme().skin.one_bit() || theme().metrics.tiny) {
        p.rect(bounds(), 0, theme().colors().background.color);
    } else {
        p.rect(bounds(), 0, 0x000000, contrast(theme().colors().background.color, 0) > 10 ? 45 : 65);
    }
}

void Overlay::tapped(int, int)
{
    if (_can_leave) {
        close();
    }
}

// --- Dialog -------------------------------------------------------------------------------------------------------

Dialog::Dialog(lv_obj_t *, Stage &stage, DialogOptions options) : Overlay(stage, options.id, {}, options.can_leave)
{
    const Theme &t = theme();
    const Metrics &m = t.metrics;
    const bool tiny = m.tiny, round = m.round && !tiny;
    name(options.title);
    lv_obj_t *in, *panel;
    int inner;
    if (round) {        // A card would lose its corners, so the dialog is as round as the screen
        _disc = m.width / 2 - t.px(12);
        _paints_behind = true;
        inner = m.width * 58 / 100;
        in = panel = in_a_column(obj(), t.px(14));
        lv_obj_set_width(panel, m.width * 70 / 100);
    } else {
        const Ref<Card> on = card(obj(), {.id = options.id + "-card", .gap = tiny ? 2 : t.px(16)});
        on->set_width(m.column() + (tiny ? 6 : 0));
        lv_obj_add_flag(on->obj(), LV_OBJ_FLAG_CLICKABLE);      // A tap on it isn't beside it
        panel = on->obj();
        in = on->content();
        inner = m.column() - 2 * m.pad;
    }
    Ref<Avatar> picture;
    if (options.icon && !tiny) {
        picture = avatar(in, {.icon = options.icon, .size = Size::Small, .tone = options.tone});
    }
    if (!options.title.empty()) {
        text(in, {.text = options.title, .title = true, .max_lines = 2});
    }
    Ref<Text> words;
    if (!options.text.empty()) {
        words = text(in, {.text = options.text, .muted = true, .max_lines = tiny ? 2 : t.text.message_lines});
    }
    // Beside each other if they fit
    const int gap = m.gap, high = t.control(Size::Medium), half = (inner - gap) / 2;
    bool fits = options.buttons.size() == 2;
    for (const DialogButton &one : options.buttons) {
        fits = fits && text_width(t.fonts.text, one.label) + (tiny ? 4 : high * 5 / 10) <= half;
    }
    lv_obj_t *row = fits ? in_a_row(in, gap) : in;
    const Ref<Overlay> self(this);
    Ref<Button> first, last;
    for (const DialogButton &one : options.buttons) {
        const bool leads = &one == &options.buttons.back();
        ButtonOptions about;
        about.label = one.label;
        about.id = one.id;
        about.variant = leads ? Variant::Solid : Variant::Soft;
        about.tone = one.tone == Tone::Primary && !leads ? Tone::Neutral : one.tone;
        about.width = fits ? half : inner;
        about.primary = leads && one.tone != Tone::Danger;
        about.on_press = [self, press = one.on_press] {
            const auto after = press;       // Closing it may be the end of this
            if (self) {
                self->close();
            }
            if (after) {
                after();
            }
        };
        last = button(row, std::move(about));
        if (!first) {
            first = last;
        }
    }
    // What doesn't fit: the picture first, then the end of the text
    const auto over = [&] {
        lv_obj_update_layout(panel);
        return lv_obj_get_height(panel) - (round ? m.height * 70 / 100 : m.height - (tiny ? 0 : 2 * t.px(20)));
    };
    if (picture && over() > 0) {
        picture->remove();
    }
    while (words && words->lines() > 1 && over() > 0) {
        words->set_max_lines(words->lines() - 1);
    }
    place(panel, LV_ALIGN_CENTER, 0);
    if (last) {
        stage.focus(options.buttons.back().tone == Tone::Danger ? first.get() : last.get());
    }
}

void Dialog::restyled()
{
    _ground = theme().colors().surface.color;
}

void Dialog::paint(Painter &p)
{
    Overlay::paint(p);
    if (_disc) {
        const Theme &t = theme();
        Look look = card_look(t, t.colors().background.color);
        look.deep = false;
        look.fill = _ground;
        p.box({bounds().w / 2 - _disc, bounds().h / 2 - _disc, 2 * _disc, 2 * _disc}, LV_RADIUS_CIRCLE, look);
    }
}

void Dialog::tapped(int x, int y)
{
    const int dx = x - bounds().w / 2, dy = y - bounds().h / 2;
    if (!_disc || dx * dx + dy * dy > _disc * _disc) {
        Overlay::tapped(x, y);
    }
}

Ref<Dialog> dialog(Stage &stage, DialogOptions options)
{
    return make<Dialog>(stage.root(), stage, std::move(options));
}

// --- Sheet --------------------------------------------------------------------------------------------------------

Sheet::Sheet(lv_obj_t *, Stage &stage, SheetOptions options) : Overlay(stage, options.id, {}, true)
{
    name(options.title);
    PageOptions about;
    about.title = options.title;
    about.height = options.height ? options.height : theme().metrics.height * (theme().metrics.tiny ? 100 : theme().metrics.round ? 86 : 76) / 100;
    _page = page(obj(), std::move(about));
    place(_page->obj(), LV_ALIGN_BOTTOM_MID, 0);
}

Ref<Sheet> sheet(Stage &stage, SheetOptions options)
{
    return make<Sheet>(stage.root(), stage, std::move(options));
}

// --- Popover ------------------------------------------------------------------------------------------------------

// Above or below something, inside the screen
static lv_point_t beside(const Theme &theme, const lv_area_t &about, Extent size, int gap, bool &below)
{
    const Metrics &m = theme.metrics;
    below = about.y1 - gap - size.h < m.inset_top + (m.round ? theme.px(20) : 2);
    int y = below ? about.y2 + gap : about.y1 - gap - size.h;
    y = LV_CLAMP(0, y, m.height - size.h);
    const int free = m.free_width(y, y + size.h), edge = (m.width - free) / 2 + (m.tiny ? 0 : theme.px(8));
    const int x = LV_CLAMP(edge, (about.x1 + about.x2) / 2 - size.w / 2, LV_MAX(edge, m.width - edge - size.w));
    return {free < size.w ? (m.width - size.w) / 2 : x, y};
}

static lv_area_t area_on(lv_obj_t *root, const Component &about)
{
    lv_obj_update_layout(root);
    lv_area_t area, from;
    lv_obj_get_coords(about.obj(), &area);
    lv_obj_get_coords(root, &from);
    lv_area_move(&area, -from.x1, -from.y1);
    return area;
}

Popover::Popover(lv_obj_t *, Component &about, int width) : Overlay(*about.stage(), about.id() + "-more", {}, true)
{
    _about = area_on(stage()->root(), about);
    _card = card(obj(), {.id = about.id() + "-card"});
    _card->set_width(width ? width : theme().metrics.tiny ? theme().metrics.column() : theme().px(290));
    lv_obj_add_flag(_card->obj(), LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(_card->obj(), [](lv_event_t *e) { static_cast<Popover *>(lv_event_get_user_data(e))->move(); }, LV_EVENT_SIZE_CHANGED, this);
    move();
}

void Popover::move()
{
    if (!_card || !stage()) {
        return;
    }
    bool below;
    lv_obj_update_layout(_card->obj());
    const lv_point_t at = beside(theme(), _about, {lv_obj_get_width(_card->obj()), lv_obj_get_height(_card->obj())}, theme().px(14), below);
    lv_obj_set_pos(_card->obj(), at.x, at.y);
}

Ref<Popover> popover(Component &about, int width)
{
    return make<Popover>(about.stage()->root(), about, width);
}

// --- Chooser ------------------------------------------------------------------------------------------------------

Chooser::Chooser(lv_obj_t *, Stage &stage, ChooserOptions options) : Overlay(stage, options.id, options.owner, true)
{
    _opaque = true;
    const Ref<Overlay> self(this);
    const auto pick = [self, then = std::move(options.list.on_pick)](int index) {
        const auto after = then;
        if (self) {
            self->close();
        }
        if (after) {
            after(index);
        }
    };
    if (options.radial) {
        RadialOptions ring;
        ring.label = options.list.title;
        ring.id = options.list.id + "-ring";
        for (int i = 0; i < options.list.count; i++) {
            ring.items.push_back(options.list.item(i));
        }
        ring.on_pick = pick;
        lv_obj_center(kit::radial(obj(), std::move(ring))->obj());
        return;
    }
    options.list.id += "-list";
    options.list.on_pick = pick;
    stage.focus(list(obj(), std::move(options.list)).get(), 0, true);
}

Ref<Chooser> chooser(Stage &stage, ChooserOptions options)
{
    return make<Chooser>(stage.root(), stage, std::move(options));
}

// --- Toast --------------------------------------------------------------------------------------------------------

static lv_timer_t *once(uint32_t ms, lv_timer_cb_t what, void *self)
{
    return lv_timer_create(what, ms, self);
}

Toast::Toast(lv_obj_t *parent, ToastOptions options)
    : Component(parent, options.action.empty() ? "toast" : make_id(options.action), options.action), _options(std::move(options)), _enter(*this, 0)
{
    lv_obj_add_flag(obj(), LV_OBJ_FLAG_FLOATING);
    set_touchable(true);
    _timer = once(_options.ms, [](lv_timer_t *timer) { static_cast<Toast *>(lv_timer_get_user_data(timer))->go(); }, this);
    if (const uint32_t ms = theme().normal()) {
        _enter.jump(1);
        _enter.go(0, ms);
    }
}

Toast::~Toast()
{
    if (_timer) {
        lv_timer_delete(_timer);
    }
}

void Toast::go()
{
    remove();
}

int Toast::icon_room() const
{
    return _options.icon || _options.tone != Tone::Neutral ? theme().icon(Size::Small) + words_gap(theme()) * 2 / 3 : 0;
}

Extent Toast::measure(int)
{
    const Theme &t = theme();
    const Face &face = t.fonts.small;
    const int pad = t.metrics.tiny ? 4 : t.px(22), ends = t.metrics.tiny ? 3 : t.px(18);
    const int top = t.metrics.inset_top + (t.metrics.tiny ? 0 : t.metrics.round ? t.px(58) : t.px(16));
    const int action = _options.action.empty() ? 0 : text_width(face, _options.action) + words_gap(t);
    const int most = LV_MIN(t.metrics.free_width(top + t.px(10), top + 2 * ends + face.line + face.cap) - t.px(4), t.metrics.column());
    _lines = wrap_text(face, _options.text, most - 2 * pad - icon_room() - action, 2);
    int width = 0;
    for (const std::string &line : _lines) {
        width = LV_MAX(width, text_width(face, line) + 1);
    }
    const Extent size = {width + 2 * pad + icon_room() + action, static_cast<int>(_lines.size() - 1) * face.line + face.cap + 2 * ends};
    lv_obj_align(obj(), LV_ALIGN_TOP_MID, 0, top - static_cast<int>(lroundf(_enter.now() * static_cast<float>(t.px(30)))));
    return size;
}

void Toast::animated(const Tween &)
{
    const Theme &t = theme();
    const int top = t.metrics.inset_top + (t.metrics.tiny ? 0 : t.metrics.round ? t.px(58) : t.px(16));
    lv_obj_align(obj(), LV_ALIGN_TOP_MID, 0, top - static_cast<int>(lroundf(_enter.now() * static_cast<float>(t.px(30)))));
}

void Toast::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const Face &face = t.fonts.small;
    const int pad = t.metrics.tiny ? 4 : t.px(22), radius = LV_MIN(t.control_radius(bounds().h), t.px(28));
    Look look = card_look(t, colors.background.color);
    if (!look.border || t.skin.surface == Surface::Chunky) {
        look.fill = colors.raised.color;
        look.ink = colors.raised.on;
    }
    look.deep = t.skin.surface == Surface::Paper;
    p.box(bounds(), radius, look);
    int left = pad;
    if (icon_room()) {
        const int size = t.icon(Size::Small);
        p.icon(_options.icon ? *_options.icon : icon_of(_options.tone), left + size / 2, bounds().cy(), size,
               readable(_options.tone == Tone::Neutral ? colors.muted : t.tone(_options.tone).color, look.fill, 3), 1.2f);
        left += icon_room();
    }
    const int high = static_cast<int>(_lines.size() - 1) * face.line + face.cap;
    p.lines(face, _lines, {left, (bounds().h - high) / 2, bounds().w, bounds().h}, Align::Left, look.ink);
    if (!_options.action.empty()) {
        p.text(face, _options.action, {0, 0, bounds().w - pad, bounds().h}, Align::Right, readable(colors.primary.color, look.fill));
    }
}

void Toast::activate(int)
{
    const Ref<Toast> self(this);
    call(_options.on_action);
    if (self) {
        go();
    }
}

void Toast::tapped(int, int)
{
    if (_options.action.empty()) {
        go();
    } else {
        activate(0);
    }
}

void Toast::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        to.push_back(about(Kind::Action));
    }
}

Result Toast::perform(const std::string &, const Operation &operation)
{
    if (operation.op != Op::Invoke) {
        return Result::Unsupported;
    }
    activate(0);
    return Result::Done;
}

Ref<Toast> toast(Stage &stage, ToastOptions options)
{
    lv_obj_t *root = stage.root();
    for (uint32_t i = lv_obj_get_child_count(root); i-- > 0;) {
        Component *one = Component::of(lv_obj_get_child(root, static_cast<int32_t>(i)));
        if (one && one->part() == Part::Toast) {
            one->remove();
        }
    }
    return make<Toast>(root, std::move(options));
}

// --- Hint ---------------------------------------------------------------------------------------------------------

Hint::Hint(lv_obj_t *parent, const Component &about, std::string text, uint32_t ms) : Component(parent, "hint", std::move(text))
{
    lv_obj_add_flag(obj(), LV_OBJ_FLAG_FLOATING);
    _about = area_on(parent, about);
    _timer = once(ms, [](lv_timer_t *timer) { static_cast<Hint *>(lv_timer_get_user_data(timer))->remove(); }, this);
}

Hint::~Hint()
{
    if (_timer) {
        lv_timer_delete(_timer);
    }
}

Extent Hint::measure(int)
{
    const Theme &t = theme();
    const Extent size = {LV_MIN(text_width(t.fonts.small, label()) + (t.metrics.tiny ? 6 : t.px(32)), t.metrics.column()), t.fonts.small.cap + (t.metrics.tiny ? 6 : t.px(26))};
    const lv_point_t at = beside(t, _about, size, t.metrics.tiny ? 3 : t.px(16), _below);
    lv_obj_set_pos(obj(), at.x, at.y);
    return size;
}

void Hint::paint(Painter &p)
{
    // The other way around than the screen, so that it stands out without a shadow
    const Theme &t = theme();
    const uint32_t fill = t.colors().background.on, ink = readable(t.colors().background.color, fill);
    p.rect(bounds(), LV_MIN(t.control_radius(bounds().h), t.px(16)), fill);
    lv_area_t area;
    lv_obj_get_coords(obj(), &area);
    lv_area_t root;
    lv_obj_get_coords(lv_obj_get_parent(obj()), &root);
    const int size = t.metrics.tiny ? 2 : t.px(8), x = LV_CLAMP(size * 3, (_about.x1 + _about.x2) / 2 - (area.x1 - root.x1), bounds().w - size * 3);
    for (int i = 0; i <= size; i++) {       // The tip
        p.rect({x - size + i, _below ? -1 - i : bounds().h + i, 2 * (size - i) + 1, 1}, 0, fill);
    }
    p.text(t.fonts.small, label(), bounds(), Align::Center, ink);
}

Ref<Hint> hint(const Component &about, std::string text, uint32_t ms)
{
    return make<Hint>(about.stage()->root(), about, std::move(text), ms);
}

} // namespace kit
