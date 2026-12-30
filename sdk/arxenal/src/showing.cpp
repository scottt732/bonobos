#include "../showing.hpp"
#include "../controls.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// Below the capitals of the last line, for letters that hang down
static int below_letters(const Theme &theme)
{
    return theme.metrics.tiny ? 1 : theme.fonts.small.cap * 4 / 10;
}

// --- QrCode -------------------------------------------------------------------------------------------------------

QrCode::QrCode(lv_obj_t *parent, QrCodeOptions options) : Component(parent, {}, options.label), _options(std::move(options))
{
    set_text(_options.text);
}

bool QrCode::set_text(const std::string &text)
{
    _options.text = text;
    _code = {};
    const bool fits = qr::encode(text, _options.level, _code);
    invalidate();
    return fits;
}

std::string QrCode::reads() const
{
    return joined({label(), fits() ? word("qr_code") : because("too_long").words});
}

int QrCode::side() const
{
    return _options.size ? _options.size : theme().metrics.tiny ? LV_MIN(62, theme().metrics.height - 2) : theme().px(240);
}

Extent QrCode::measure(int)
{
    const Theme &t = theme();
    const bool named = !label().empty() && !t.metrics.tiny;
    return {side(), side() + (named ? t.px(18) + t.fonts.small.cap + below_letters(t) : 0)};
}

void QrCode::paint(Painter &p)
{
    const Theme &t = theme();
    const int side = this->side();
    p.rect({0, 0, side, side}, t.metrics.tiny ? 0 : LV_MIN(t.card_radius(), side / 16), 0xFFFFFF);
    if (fits()) {
        const int each = LV_MAX(1, side / (_code.size + 8)), from = (side - each * _code.size) / 2;     // Whole pixels, or the edges blur
        for (int y = 0; y < _code.size; y++) {
            for (int x = 0; x < _code.size;) {              // Dark ones beside each other in one go
                int run = 0;
                while (_code.at(x + run, y)) {
                    run++;
                }
                p.rect({from + x * each, from + y * each, run * each, each}, 0, 0x000000);
                x += run + 1;
            }
        }
    } else {
        p.text(t.fonts.small, because("too_long").words, {4, 0, side - 8, side}, Align::Center, 0x000000);
    }
    if (bounds().h > side) {
        p.text(t.fonts.small, label(), {0, side + t.px(18), side, t.fonts.small.cap}, Align::Center, readable(t.colors().muted, behind()));
    }
}

Ref<QrCode> qr_code(lv_obj_t *parent, QrCodeOptions options)
{
    return make<QrCode>(parent, std::move(options));
}

// --- LogView ------------------------------------------------------------------------------------------------------

LogView::LogView(lv_obj_t *parent, LogViewOptions options) : Component(parent, options.id.empty() && options.label.empty() ? "log" : options.id, options.label), _options(std::move(options))
{
    _options.rows = LV_MAX(1, _options.rows);
    _options.most = LV_MAX(_options.rows, _options.most);
    if (count() > _options.most) {
        _gone = count() - _options.most;
        _options.lines.erase(_options.lines.begin(), _options.lines.begin() + _gone);
    }
    set_width(_options.width);
    set_touchable(true);
}

void LogView::add(std::string line)
{
    _options.lines.push_back(std::move(line));
    if (!follows()) {
        _new++;
    }
    if (count() > _options.most) {
        _options.lines.erase(_options.lines.begin());
        _gone++;
        _last = LV_MAX(LV_MIN(_options.rows, count()) - 1, _last - 1);      // What is in view stays, until it is what goes
    }
    invalidate();
    changed();
}

void LogView::clear()
{
    _gone += count();
    _options.lines.clear();
    _new = -1;
    invalidate();
    changed();
}

void LogView::to_end()
{
    _new = -1;
    invalidate();
    changed();
}

void LogView::show(int last)
{
    last = LV_CLAMP(LV_MIN(_options.rows, count()) - 1, last, count() - 1);
    if (last == this->last()) {
        return;
    }
    if (last >= count() - 1) {
        to_end();
        return;
    }
    _new = follows() ? 0 : LV_MIN(_new, count() - 1 - last);        // Those that came into view aren't new any more
    _last = last;
    invalidate();
    changed();
}

void LogView::turned(int steps)
{
    show(last() + LV_CLAMP(-count(), steps, count()));
}

void LogView::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    one.label = label().empty() ? word("log") : label();
    if (unseen()) {
        one.label = word("label_and_value", {{"label", one.label}, {"value", word("n_new", {{"n", std::to_string(unseen())}})}});
    }
    const int from = LV_MAX(0, last() - 100);
    for (int i = from; i < LV_MIN(count(), from + 101); i++) {
        one.items.push_back({id_of(i), _options.lines[static_cast<size_t>(i)], false});
    }
    one.items_start = from;
    one.total = count();
    one.focused = count() ? last() : -1;
    to.push_back(std::move(one));
}

Result LogView::perform(const std::string &, const Operation &operation)
{
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = count() ? moved_by(last(), operation, count()) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        show(to);
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (count() == 0) {
        return Result::NoEffect;
    }
    for (int i = 0; i < count() && !operation.option.empty(); i++) {
        if (id_of(i) == operation.option) {
            show(i);
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::Done : Result::UnknownOption;
}

static int log_pad(const Theme &theme)
{
    return sizes::LOG_PAD.of(theme);
}

static int log_line(const Theme &theme)
{
    return theme.metrics.tiny ? theme.fonts.small.cap + 1 : theme.fonts.small.line;
}

Extent LogView::measure(int width)
{
    const Theme &t = theme();
    const int head = label().empty() ? 0 : sizes::HEAD.of(t);
    return {width == NATURAL ? t.metrics.column() : width, head + 2 * log_pad(t) + (_options.rows - 1) * log_line(t) + t.fonts.small.cap};
}

Box LogView::stop_box(int) const
{
    const int head = label().empty() ? 0 : sizes::HEAD.of(theme());
    return {0, head, bounds().w, bounds().h - head};
}

// Over the lower end of the lines, where they are least likely to have words
Box LogView::badge_box() const
{
    const Theme &t = theme();
    const int high = t.fonts.small.cap + (t.metrics.tiny ? 2 : t.px(18)), wide = text_width(t.fonts.small, word("n_new", {{"n", std::to_string(unseen())}})) + (t.metrics.tiny ? 6 : t.px(52));
    return {bounds().w - wide - (t.metrics.tiny ? 1 : t.px(12)), bounds().h - high - (t.metrics.tiny ? 1 : t.px(10)), wide, high};
}

void LogView::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int head = label().empty() ? 0 : sizes::HEAD.of(t), pad = log_pad(t);
    if (head) {
        p.text(t.body(), label(), {0, 0, bounds().w, head}, Align::Left, readable(t.colors().background.on, behind()));
    }
    Look look = card_look(t, behind());
    look.deep = false;
    const Box card = {0, head, bounds().w, bounds().h - head};
    p.box(card, stop_radius(0), look);
    if (count() == 0) {
        p.text(t.fonts.small, word("no_points"), card, Align::Center, readable(t.colors().muted, look.fill));
        return;
    }
    const int first = LV_MAX(0, last() - _options.rows + 1);
    for (int i = first; i <= last(); i++) {
        const bool newest = i == count() - 1;
        p.text(t.fonts.small, _options.lines[static_cast<size_t>(i)], {pad, card.y + pad + (i - first) * log_line(t), card.w - 2 * pad, t.fonts.small.cap}, Align::Left, newest ? look.ink : readable(t.colors().muted, look.fill));
    }
    if (unseen()) {
        Look badge = control_look(t, Variant::Solid, Tone::Primary, 0, look.fill);
        badge.deep = badge.shines = false;
        const Box box = badge_box();
        p.box(box, t.control_radius(box.h), badge);
        const int size = tiny ? 0 : t.icon(Size::Small) * 8 / 10;
        if (size) {
            p.icon(icons::chevron_down, box.x + t.px(18), box.cy(), size, badge.ink, 1.3f);
        }
        p.text(t.fonts.small, word("n_new", {{"n", std::to_string(unseen())}}), {box.x + size, box.y, box.w - size, box.h}, Align::Center, badge.ink);
    }
}

bool LogView::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _dragged = last();
    } else if (touch.phase == Touch::Drag && LV_ABS(touch.dy) >= LV_ABS(touch.dx)) {
        const int before = last();
        show(_dragged - touch.dy / LV_MAX(1, log_line(theme())));
        return last() != before || last() != _dragged;          // At its end the page under it goes on
    }
    return false;
}

void LogView::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    if (take_dial(0, true) && unseen() && badge_box().inset(-theme().px(10)).contains(x, y)) {
        to_end();
    }
}

Ref<LogView> log_view(lv_obj_t *parent, LogViewOptions options)
{
    return make_with<LogView>(parent, std::move(options));
}

// --- KeyValues ----------------------------------------------------------------------------------------------------

KeyValues::KeyValues(lv_obj_t *parent, KeyValuesOptions options) : Component(parent, {}, options.title), _options(std::move(options))
{
    give_ids(_options.rows);
    set_width(_options.width);
}

void KeyValues::set_rows(std::vector<KeyValue> rows)
{
    give_ids(rows);
    _options.rows = std::move(rows);
    resize();
}

bool KeyValues::set_value(const std::string &id, std::string value)
{
    for (KeyValue &one : _options.rows) {
        if (one.id == id) {
            one.value = std::move(value);
            resize();
            return true;
        }
    }
    return false;
}

std::string KeyValues::reads() const
{
    std::vector<std::string> all = {label()};
    for (const KeyValue &one : _options.rows) {
        all.push_back(one.label.empty() ? one.value : word("label_and_value", {{"label", one.label}, {"value", one.value.empty() ? word("not_set") : one.value}}));
    }
    return sentences(all);
}

static int row_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 4 : theme.px(22);
}

Extent KeyValues::measure(int width)
{
    const Theme &t = theme();
    const Face &face = t.fonts.small;
    if (width == NATURAL) {
        width = t.metrics.column();
    }
    int high = label().empty() ? 0 : t.body().cap + row_gap(t);
    _below.assign(_options.rows.size(), {});
    for (size_t i = 0; i < _options.rows.size(); i++) {
        const KeyValue &one = _options.rows[i];
        if (text_width(face, one.label) + text_width(face, one.value) + t.words_gap() + 2 > width) {
            _below[i] = wrap_text(face, one.value, width, 20, true);
        }
        high += face.cap + (_below[i].empty() ? 0 : (t.metrics.tiny ? 3 : t.px(12)) + static_cast<int>(_below[i].size() - 1) * face.line + face.cap) + (i + 1 < _options.rows.size() ? row_gap(t) : 0);
    }
    return {width, high + 1 + below_letters(t)};
}

void KeyValues::paint(Painter &p)
{
    const Theme &t = theme();
    const Face &face = t.fonts.small;
    const uint32_t muted = readable(t.colors().muted, behind()), text = readable(t.colors().background.on, behind());
    int y = 1;
    if (!label().empty()) {
        p.text(t.body(), label(), {0, y, bounds().w, t.body().cap}, Align::Left, text);
        y += t.body().cap + row_gap(t);
    }
    for (size_t i = 0; i < _options.rows.size() && i < _below.size(); i++) {
        const KeyValue &one = _options.rows[i];
        if (i && !t.metrics.tiny) {
            p.rect({0, y - row_gap(t) / 2, bounds().w, 1}, 0, dividing_line(t, behind()));
        }
        p.text(face, one.label, {0, y, bounds().w, face.cap}, Align::Left, muted);
        if (_below[i].empty()) {
            const int wide = text_width(face, one.value) + 1;
            p.text(face, one.value, {bounds().w - wide, y, wide, face.cap}, Align::Right, text);
        } else {
            y += face.cap + (t.metrics.tiny ? 3 : t.px(12));
            p.lines(face, _below[i], {0, y, bounds().w, face.cap}, Align::Left, text);
            y += static_cast<int>(_below[i].size() - 1) * face.line;
        }
        y += face.cap + row_gap(t);
    }
}

Ref<KeyValues> key_values(lv_obj_t *parent, KeyValuesOptions options)
{
    return make<KeyValues>(parent, std::move(options));
}

// --- CodeBlock ----------------------------------------------------------------------------------------------------

CodeBlock::CodeBlock(lv_obj_t *parent, CodeBlockOptions options) : Component(parent, options.id.empty() && options.label.empty() ? "code" : options.id, options.label), _options(std::move(options))
{
    set_width(_options.width);
    set_touchable(_options.rows > 0);
}

void CodeBlock::set_text(std::string text)
{
    _options.text = std::move(text);
    _from = 0;
    resize();
}

std::string CodeBlock::reads() const
{
    return sentences({label(), _options.text});
}

const Face &CodeBlock::face() const
{
    const Fonts &fonts = theme().fonts;
    return fonts.mono.font && !theme().metrics.tiny ? fonts.mono : fonts.small;
}

int CodeBlock::letter() const
{
    int widest = 1;
    for (const char *one = "MW@0m"; *one; one++) {
        widest = LV_MAX(widest, text_width(face(), one, 1));
    }
    const Fonts &fonts = theme().fonts;
    return theme().metrics.tiny || fonts.mono.font ? widest : widest * 8 / 10;        // The widest letters of another font may touch
}

int CodeBlock::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

static int code_line(const Theme &theme, const Face &face)
{
    return theme.metrics.tiny ? face.cap + 1 : face.line;
}

static int digits_of(size_t lines)
{
    return static_cast<int>(std::to_string(lines).size());
}

Extent CodeBlock::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        width = t.metrics.column();
    }
    std::vector<std::string> given(1);
    for (const char one : _options.text) {
        if (one == '\n') {
            given.emplace_back();
        } else {
            given.back() += one == '\t' ? std::string(2, ' ') : std::string(1, one);
        }
    }
    const int numbers = _options.numbers ? digits_of(given.size()) + 1 : 0;
    const int fit = LV_MAX(4, (width - 2 * log_pad(t)) / letter() - numbers);
    _lines.clear();
    for (size_t i = 0; i < given.size(); i++) {
        std::string row;
        int letters = 0;
        bool first = true;
        for (size_t at = 0; at < given[i].size();) {
            const size_t from = at;
            next_letter(given[i].data(), given[i].size(), at);
            if (letters == fit) {
                _lines.push_back({first ? static_cast<int>(i) + 1 : 0, std::exchange(row, {})});
                letters = 0;
                first = false;
            }
            row.append(given[i], from, at - from);
            letters++;
        }
        _lines.push_back({first ? static_cast<int>(i) + 1 : 0, std::move(row)});
    }
    _from = LV_CLAMP(0, _from, LV_MAX(0, static_cast<int>(_lines.size()) - rows()));
    return {width, head() + 2 * log_pad(t) + (rows() - 1) * code_line(t, face()) + face().cap};
}

void CodeBlock::scroll_to(int row)
{
    _from = LV_CLAMP(0, row, LV_MAX(0, static_cast<int>(_lines.size()) - rows()));
    invalidate();
}

void CodeBlock::turned(int steps)
{
    scroll_to(_from + LV_CLAMP(-100000, steps, 100000));
}

bool CodeBlock::touch(const Touch &touch)
{
    if (touch.phase == Touch::Down) {
        _dragged_from = _from;
    } else if (touch.phase == Touch::Drag && LV_ABS(touch.dy) >= LV_ABS(touch.dx)) {
        const int before = _from;
        scroll_to(_dragged_from - touch.dy / LV_MAX(1, code_line(theme(), face())));
        return _from != before || _from != _dragged_from;
    }
    return false;
}

void CodeBlock::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    const int head = this->head(), pad = log_pad(t), each = letter(), high = code_line(t, face());
    if (head) {
        p.text(t.body(), label(), {0, 0, bounds().w, head}, Align::Left, readable(t.colors().background.on, behind()));
    }
    Look look = card_look(t, behind());
    look.deep = false;
    const Box card = {0, head, bounds().w, bounds().h - head};
    p.box(card, stop_radius(0), look);
    const uint32_t muted = readable(t.colors().muted, look.fill);
    const int digits = _options.numbers ? digits_of(static_cast<size_t>(std::max_element(_lines.begin(), _lines.end(), [](const Line &a, const Line &b) { return a.number < b.number; })->number)) : 0;
    const int left = pad + (digits ? (digits + 1) * each : 0);
    for (int i = 0; i < rows() && _from + i < static_cast<int>(_lines.size()); i++) {
        const Line &line = _lines[static_cast<size_t>(_from + i)];
        const int y = card.y + pad + i * high;
        if (digits && line.number) {
            p.text(face(), std::to_string(line.number), {pad, y, digits * each, face().cap}, Align::Right, muted);
        }
        int x = left;
        for (size_t at = 0; at < line.text.size(); x += each) {
            const size_t from = at;
            next_letter(line.text.data(), line.text.size(), at);
            if (line.text[from] != ' ') {
                p.text(face(), line.text.substr(from, at - from), {x - each, y, 3 * each, face().cap}, Align::Center, look.ink);
            }
        }
    }
    if (const int all = static_cast<int>(_lines.size()); all > rows()) {
        const int wide = tiny ? 1 : t.px(4), room = card.h - 2 * pad, part = LV_MAX(tiny ? 3 : t.px(16), room * rows() / all);
        p.rect({card.right() - (tiny ? 2 : t.px(9)), card.y + pad + (room - part) * _from / LV_MAX(1, all - rows()), wide, part}, wide / 2, readable(t.colors().primary.color, look.fill, 3));
    }
}

Ref<CodeBlock> code_block(lv_obj_t *parent, CodeBlockOptions options)
{
    return make_with<CodeBlock>(parent, std::move(options));
}

// --- BadgeRow -----------------------------------------------------------------------------------------------------

BadgeRow::BadgeRow(lv_obj_t *parent, BadgeRowOptions options) : Component(parent, {}, options.label), _options(std::move(options))
{
    set_width(_options.width);
}

void BadgeRow::set_badges(std::vector<BadgeOptions> badges)
{
    _options.badges = std::move(badges);
    resize();
}

std::string BadgeRow::reads() const
{
    std::vector<std::string> all;
    for (const BadgeOptions &one : _options.badges) {
        all.push_back(one.text);
    }
    const std::string says = joined(all);
    return label().empty() || says.empty() ? says : word("label_and_value", {{"label", label()}, {"value", says}});
}

std::vector<BadgeOptions> BadgeRow::shown() const
{
    std::vector<BadgeOptions> all = _options.badges;
    if (_options.most > 0 && static_cast<int>(all.size()) > _options.most) {
        const size_t more = all.size() - static_cast<size_t>(_options.most);
        all.resize(static_cast<size_t>(_options.most));
        all.push_back({.text = word("n_more", {{"n", std::to_string(more)}}), .tone = Tone::Neutral, .variant = Variant::Soft});
    }
    return all;
}

Extent BadgeRow::measure(int width)
{
    const Theme &t = theme();
    const int gap = t.metrics.tiny ? 2 : t.px(10), high = badge_size(t, "0").h, most = width == NATURAL ? t.metrics.column() : width;
    const std::vector<BadgeOptions> all = shown();
    _places.clear();
    int x = 0, y = 0, widest = 0;
    size_t first = 0;
    const auto close = [&] {                    // A row is full
        const int by = _options.align == Align::Left || width == NATURAL ? 0 : (most - (x - gap)) / (_options.align == Align::Center ? 2 : 1);
        for (size_t i = first; i < _places.size(); i++) {
            _places[i].x += by;
        }
        first = _places.size();
        widest = LV_MAX(widest, x - gap);
        x = 0;
    };
    for (const BadgeOptions &one : all) {
        const Extent size = badge_size(t, one.text);
        const int wide = LV_MIN(size.w, most);
        if (x && x + wide > most) {
            close();
            y += high + gap;
        }
        _places.push_back({x, y + (high - size.h) / 2, wide, size.h});
        x += wide + gap;
    }
    if (!all.empty()) {
        close();
    }
    return {width == NATURAL ? LV_MAX(1, widest) : width, y + high};
}

void BadgeRow::paint(Painter &p)
{
    const std::vector<BadgeOptions> all = shown();
    for (size_t i = 0; i < all.size() && i < _places.size(); i++) {
        paint_badge(p, _places[i], all[i], behind());
    }
}

Ref<BadgeRow> badge_row(lv_obj_t *parent, BadgeRowOptions options)
{
    return make<BadgeRow>(parent, std::move(options));
}

// --- StepProgress -------------------------------------------------------------------------------------------------

StepProgress::StepProgress(lv_obj_t *parent, StepProgressOptions options) : Component(parent, "step-progress", {}), _options(std::move(options)), _at(*this, 0)
{
    set(_options.step, _options.value);
    _at.jump(_at.target());
    set_width(_options.width);
}

void StepProgress::set(int step, float value)
{
    _options.step = LV_CLAMP(0, step, count());
    _options.value = std::isfinite(value) && _options.step < count() ? LV_CLAMP(0.0f, value, 1.0f) : 0;
    _at.go(static_cast<float>(_options.step) + _options.value, theme().normal());
    invalidate();
}

static std::string step_words(int step, int count)
{
    return word("step_of", {{"n", std::to_string(step + 1)}, {"all", std::to_string(count)}});
}

std::string StepProgress::reads() const
{
    if (count() == 0) {
        return {};
    }
    if (_options.step >= count()) {
        return word("all_done");
    }
    return joined({step_words(_options.step, count()), _options.steps[static_cast<size_t>(_options.step)], _options.value > 0 ? number_text(_options.value * 100, 1, "%") : std::string()});
}

Extent StepProgress::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, sizes::HEAD.of(t) + (t.metrics.tiny ? 6 : t.px(20))};
}

void StepProgress::paint(Painter &p)
{
    const Theme &t = theme();
    const int all = count(), head = sizes::HEAD.of(t), high = sizes::STEPS_TRACK.of(t), gap = sizes::STEPS_GAP.of(t);
    if (all == 0) {
        return;
    }
    const bool over = _options.step >= all;
    const std::string right = over ? std::string() : t.metrics.tiny ? std::to_string(_options.step + 1) + "/" + std::to_string(all) : step_words(_options.step, all);
    const int wide = text_width(t.fonts.small, right) + 1;
    p.text(t.fonts.small, right, {bounds().w - wide, 0, wide, head}, Align::Right, readable(t.colors().muted, behind()));
    p.text(t.body(), over ? word("all_done") : _options.steps[static_cast<size_t>(_options.step)], {0, 0, bounds().w - wide - t.metrics.gap, head}, Align::Left, readable(t.colors().background.on, behind()));
    const uint32_t color = t.skin.one_bit() ? 0xFFFFFF : readable(tone_color(t, over ? Tone::Success : _options.tone), behind(), 3);
    for (int i = 0; i < all; i++) {
        const int from = (bounds().w + gap) * i / all, to = (bounds().w + gap) * (i + 1) / all - gap;
        p.track({from, head + (bounds().h - head - high) / 2, LV_MAX(high + 1, to - from), high}, 0, LV_CLAMP(0.0f, _at.now() - static_cast<float>(i), 1.0f), color);
    }
}

Ref<StepProgress> step_progress(lv_obj_t *parent, StepProgressOptions options)
{
    return make<StepProgress>(parent, std::move(options));
}

} // namespace arx
