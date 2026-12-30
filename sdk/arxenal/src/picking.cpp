#include "../picking.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *other)
{
    return id.empty() && label.empty() ? other : id;
}

static int row_height(const Theme &theme)
{
    return theme.metrics.tiny ? theme.control(Size::Small) : theme.control(Size::Medium) * 9 / 10;
}

// --- Tree ---------------------------------------------------------------------------------------------------------

Tree::Tree(lv_obj_t *parent, TreeOptions options) : Component(parent, id_or(options.id, options.label, "tree"), options.label), _options(std::move(options))
{
    give_ids(_options.nodes);
    lay_out();
    set_width(_options.width);
    set_touchable(true);
}

const TreeNode *Tree::find(const std::string &id) const
{
    for (const TreeNode &one : _options.nodes) {
        if (one.id == id) {
            return &one;
        }
    }
    return nullptr;
}

bool Tree::is_open(const std::string &id) const
{
    return std::find(_options.open.begin(), _options.open.end(), id) != _options.open.end();
}

void Tree::lay_out()
{
    _rows.clear();
    // Each once: one that is in itself, by whatever way, is never reached
    const std::function<void(const std::string &, int)> below = [&](const std::string &parent, int level) {
        for (size_t i = 0; i < _options.nodes.size(); i++) {
            const TreeNode &one = _options.nodes[i];
            if (one.parent != parent) {
                continue;
            }
            const bool has_more = std::any_of(_options.nodes.begin(), _options.nodes.end(), [&](const TreeNode &other) { return other.parent == one.id; });
            _rows.push_back({i, level, has_more});
            if (has_more && is_open(one.id)) {
                below(one.id, level + 1);
            }
        }
    };
    below("", 0);
}

std::vector<std::string> Tree::shown_ids() const
{
    std::vector<std::string> all;
    for (const Shown &one : _rows) {
        all.push_back(_options.nodes[one.node].id);
    }
    return all;
}

void Tree::rows_changed(const std::vector<std::string> &before)
{
    lay_out();
    const std::vector<std::string> now = shown_ids();
    resize();
    stage()->rearranged(*this, [&](int stop) {
        const auto at = stop < static_cast<int>(before.size()) ? std::find(now.begin(), now.end(), before[static_cast<size_t>(stop)]) : now.end();
        return at == now.end() ? -1 : static_cast<int>(at - now.begin());
    });
}

void Tree::set_nodes(std::vector<TreeNode> nodes)
{
    const std::vector<std::string> before = shown_ids();
    give_ids(nodes);
    _options.nodes = std::move(nodes);
    if (!find(_options.chosen)) {
        _options.chosen.clear();
    }
    rows_changed(before);
}

void Tree::set_open(const std::string &id, bool open)
{
    if (!find(id) || is_open(id) == open) {
        return;
    }
    const std::vector<std::string> before = shown_ids();
    if (open) {
        _options.open.push_back(id);
    } else {
        _options.open.erase(std::remove(_options.open.begin(), _options.open.end(), id), _options.open.end());
    }
    rows_changed(before);
}

void Tree::choose(const std::string &id)
{
    if (!id.empty() && !find(id)) {
        return;
    }
    _options.chosen = id;
    const TreeNode *one = find(id);
    for (size_t i = 0; one && !one->parent.empty() && i < _options.nodes.size(); i++) {     // No further up than there are nodes
        set_open(one->parent, true);
        one = find(one->parent);
    }
    invalidate();
    changed();
}

void Tree::flip(const std::string &id, bool open)
{
    if (is_open(id) != open) {
        set_open(id, open);
        call(_options.on_open, id, open);
    }
}

void Tree::pick(const std::string &id)
{
    if (id != _options.chosen) {
        _options.chosen = id;
        invalidate();
        changed();
        call(_options.on_change, id);
    }
}

void Tree::activate(int stop)
{
    if (stop < 0 || stop >= stops()) {
        return;
    }
    const Shown &row = _rows[static_cast<size_t>(stop)];
    const std::string id = _options.nodes[row.node].id;
    if (row.has_more) {
        flip(id, !is_open(id));
    } else {
        pick(id);
    }
}

int Tree::pitch() const
{
    return row_height(theme());
}

static int tree_head(const Theme &theme, const std::string &label)
{
    return label.empty() ? 0 : sizes::HEAD.of(theme);
}

Box Tree::stop_box(int stop) const
{
    return {0, tree_head(theme(), label()) + stop * pitch(), bounds().w, pitch()};
}

int Tree::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(pitch()), theme().px(16));
}

Extent Tree::measure(int width)
{
    return {width == NATURAL ? theme().metrics.column() : width, LV_MAX(1, tree_head(theme(), label()) + stops() * pitch())};
}

void Tree::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const uint32_t text = readable(colors.background.on, behind()), muted = readable(colors.muted, behind(), 3);
    const int size = t.icon(Size::Small), pad = tiny ? 1 : t.px(10), step = tiny ? 6 : t.px(26);
    p.text(t.body(), label(), {0, 0, bounds().w, tree_head(t, label())}, Align::Left, text);
    for (int i = 0; i < stops(); i++) {
        const Shown &row = _rows[static_cast<size_t>(i)];
        const TreeNode &one = _options.nodes[row.node];
        const Box box = stop_box(i);
        const bool chosen = one.id == _options.chosen && !row.has_more;
        if (pressed_stop() == i && (state() & PRESSED)) {
            p.rect(box, stop_radius(i), row_pressed(t, behind()));
        }
        int left = pad + LV_MIN(row.level, 6) * step, right = box.right() - pad;
        if (row.has_more) {
            p.icon(is_open(one.id) ? icons::chevron_down : icons::chevron_right, left + size / 2, box.cy(), size, muted);
        }
        left += size + (tiny ? 2 : t.px(8));
        if (one.icon && !tiny) {
            p.icon(*one.icon, left + size / 2, box.cy(), size, chosen ? readable(colors.primary.color, behind(), 3) : muted);
            left += size + t.px(10);
        }
        if (chosen) {
            p.icon(icons::check, right - size / 2, box.cy(), size, readable(colors.primary.color, behind(), 3), 1.4f);
            right -= size + t.words_gap() / 2;
        }
        if (!one.detail.empty() && !tiny) {
            const int wide = LV_MIN(text_width(t.fonts.small, one.detail) + 1, (right - left) / 2);
            p.text(t.fonts.small, one.detail, {right - wide, box.y, wide, box.h}, Align::Right, readable(colors.muted, behind()));
            right -= wide + t.words_gap() / 2;
        }
        p.text(t.body(), one.label, {left, box.y, right - left, box.h}, Align::Left, chosen ? readable(colors.primary.color, behind()) : text);
    }
}

void Tree::describe(std::vector<Affordance> &to) const
{
    Affordance list = about(Kind::List);
    list.label = label().empty() ? word("tree") : label();
    const int on = focused_stop();
    for (size_t i = 0; i < _rows.size(); i++) {
        const TreeNode &one = _options.nodes[_rows[i].node];
        if (!_rows[i].has_more) {
            list.focused = static_cast<int>(i) == on ? static_cast<int>(list.items.size()) : list.focused;
            list.items.push_back({one.id, one.label, one.id == _options.chosen});
        }
    }
    list.total = static_cast<int>(list.items.size());
    to.push_back(std::move(list));
    for (const Shown &row : _rows) {
        if (row.has_more) {
            Affordance one = about(Kind::Toggle);
            const TreeNode &node = _options.nodes[row.node];
            one.id = id() + "-open-" + node.id;
            one.label = word("label_and_part", {{"label", node.label}, {"part", word("part_open")}});
            one.on = is_open(node.id);
            one.changed = false;                // The list says so
            one.now.clear();
            to.push_back(std::move(one));
        }
    }
}

Result Tree::perform(const std::string &which, const Operation &operation)
{
    if (which != id()) {
        bool on = false;
        const Result can = switch_only(operation, on);
        for (const Shown &row : _rows) {
            const std::string node = _options.nodes[row.node].id;
            if (can == Result::Done && row.has_more && id() + "-open-" + node == which) {
                flip(node, on);
                return can;
            }
        }
        return can == Result::Done ? Result::Unknown : can;
    }
    // Only what can be picked counts here
    std::vector<int> stops;
    int now = -1;
    for (int i = 0; i < this->stops(); i++) {
        if (!_rows[static_cast<size_t>(i)].has_more) {
            now = i == focused_stop() ? static_cast<int>(stops.size()) : now;
            stops.push_back(i);
        }
    }
    const int count = static_cast<int>(stops.size());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = count ? moved_by(now, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        stage()->turn_to(this, stops[static_cast<size_t>(to)]);
        changed();
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (count == 0) {
        return Result::NoEffect;
    }
    for (int i = 0; i < count; i++) {
        const std::string node = _options.nodes[_rows[static_cast<size_t>(stops[static_cast<size_t>(i)])].node].id;
        if (operation.option.empty() ? i == now : node == operation.option) {
            pick(node);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

Ref<Tree> tree(lv_obj_t *parent, TreeOptions options)
{
    return make_with<Tree>(parent, std::move(options));
}

// --- TransferList -------------------------------------------------------------------------------------------------

TransferList::TransferList(lv_obj_t *parent, TransferListOptions options) : Component(parent, id_or(options.id, options.label, "transfer"), options.label), _options(std::move(options))
{
    give_ids(_options.items);
    keep_what_is_there();
    set_width(_options.width);
    set_touchable(true);
}

// Each once, and nothing that isn't an item
void TransferList::keep_what_is_there()
{
    std::vector<std::string> kept;
    for (const std::string &id : _options.chosen) {
        const bool there = std::any_of(_options.items.begin(), _options.items.end(), [&](const TransferItem &one) { return one.id == id; });
        if (there && std::find(kept.begin(), kept.end(), id) == kept.end()) {
            kept.push_back(id);
        }
    }
    _options.chosen = std::move(kept);
}

std::vector<size_t> TransferList::order() const
{
    std::vector<size_t> all;
    for (size_t i = 0; i < _options.items.size(); i++) {
        if (std::find(_options.chosen.begin(), _options.chosen.end(), _options.items[i].id) == _options.chosen.end()) {
            all.push_back(i);
        }
    }
    for (const std::string &id : _options.chosen) {
        for (size_t i = 0; i < _options.items.size(); i++) {
            if (_options.items[i].id == id) {
                all.push_back(i);
            }
        }
    }
    return all;
}

// The dial goes with the row that it is on
template <class Change> static void rearrange(Component &one, Stage &stage, const std::function<std::vector<std::string>()> &ids, const Change &change)
{
    const std::vector<std::string> before = ids();
    change();
    const std::vector<std::string> now = ids();
    stage.rearranged(one, [&](int stop) {
        const auto at = stop < static_cast<int>(before.size()) ? std::find(now.begin(), now.end(), before[static_cast<size_t>(stop)]) : now.end();
        return at == now.end() ? -1 : static_cast<int>(at - now.begin());
    });
}

static std::vector<std::string> ids_in(const std::vector<TransferItem> &items, const std::vector<size_t> &order)
{
    std::vector<std::string> all;
    for (const size_t i : order) {
        all.push_back(items[i].id);
    }
    return all;
}

void TransferList::set_chosen(std::vector<std::string> ids)
{
    forgive();
    rearrange(*this, *stage(), [this] { return ids_in(_options.items, order()); }, [&] {
        _options.chosen = std::move(ids);
        keep_what_is_there();
        resize();
    });
}

void TransferList::set_items(std::vector<TransferItem> items)
{
    give_ids(items);
    rearrange(*this, *stage(), [this] { return ids_in(_options.items, order()); }, [&] {
        _options.items = std::move(items);
        keep_what_is_there();
        resize();
    });
}

void TransferList::forgive()
{
    if (_refused) {
        _refused = {};
        invalidate();
    }
}

bool TransferList::move(const std::string &id)
{
    std::vector<std::string> ids = _options.chosen;
    const auto at = std::find(ids.begin(), ids.end(), id);
    if (at != ids.end()) {
        ids.erase(at);
    } else if (full()) {
        _refused = because("too_many");
        invalidate();
        return false;
    } else {
        ids.push_back(id);
    }
    forgive();
    set_chosen(std::move(ids));
    call(_options.on_change, _options.chosen);
    return true;
}

void TransferList::activate(int stop)
{
    if (stop >= 0 && stop < stops()) {
        move(_options.items[order()[static_cast<size_t>(stop)]].id);
    }
}

int TransferList::pitch() const
{
    return row_height(theme());
}

int TransferList::head() const
{
    return sizes::HEAD.of(theme());
}

Box TransferList::stop_box(int stop) const
{
    const int first = available(), gap = theme().metrics.gap;
    return {0, stop < first ? head() + stop * pitch() : 2 * head() + LV_MAX(1, first) * pitch() + gap + (stop - first) * pitch(), bounds().w, pitch()};
}

int TransferList::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(pitch()), theme().px(16));
}

// A list with nothing in it has room for the words that say so
Extent TransferList::measure(int width)
{
    const int first = LV_MAX(1, available()), second = LV_MAX(1, static_cast<int>(_options.chosen.size()));
    return {width == NATURAL ? theme().metrics.column() : width, 2 * head() + (first + second) * pitch() + theme().metrics.gap};
}

void TransferList::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const std::vector<size_t> all = order();
    const uint32_t text = readable(colors.background.on, behind()), muted = readable(colors.muted, behind());
    const int size = t.icon(Size::Small), pad = tiny ? 1 : t.px(10);
    int top = 0;
    for (const bool second : {false, true}) {
        const int count = second ? static_cast<int>(_options.chosen.size()) : available();
        const std::string given = second ? _options.chosen_label : _options.available_label;
        const std::string right = second && _refused ? _refused.words : second && _options.most ? word("digits_of", {{"n", std::to_string(count)}, {"all", std::to_string(_options.most)}}) : std::to_string(count);
        const int wide = text_width(t.fonts.small, right) + 1;
        p.text(t.fonts.small, right, {bounds().w - wide, top, wide, head()}, Align::Right, second && _refused ? readable(colors.danger.color, behind()) : muted);
        p.text(t.body(), given.empty() ? word(second ? "chosen" : "available") : given, {0, top, bounds().w - wide - t.metrics.gap, head()}, Align::Left, text);
        top += head();
        if (!tiny) {
            p.rect({0, top - 1, bounds().w, 1}, 0, dividing_line(t, behind()));
        }
        if (count == 0) {
            p.text(t.fonts.small, word("none"), {pad, top, bounds().w - 2 * pad, pitch()}, Align::Left, muted);
        }
        top += LV_MAX(1, count) * pitch() + t.metrics.gap;
    }
    for (int i = 0; i < stops(); i++) {
        const bool second = i >= available();
        const Box box = stop_box(i);
        if (pressed_stop() == i && (state() & PRESSED)) {
            p.rect(box, stop_radius(i), row_pressed(t, behind()));
        }
        p.icon(second ? icons::minus : icons::plus, box.right() - pad - size / 2, box.cy(), size, !second && full() ? no_further(text, t, behind()) : readable(second ? colors.muted : colors.primary.color, behind(), 3), 1.3f);
        p.text(t.body(), _options.items[all[static_cast<size_t>(i)]].label, {box.x + pad, box.y, box.w - 3 * pad - size, box.h}, Align::Left, text);
    }
}

void TransferList::describe(std::vector<Affordance> &to) const
{
    const std::vector<size_t> all = order();
    const std::string name = label().empty() ? std::string() : label();
    for (const bool second : {false, true}) {
        Affordance one = about(Kind::List);
        const std::string given = second ? _options.chosen_label : _options.available_label, side = given.empty() ? word(second ? "chosen" : "available") : given;
        one.id += second ? "-chosen" : "-available";
        one.label = name.empty() ? side : word("label_and_part", {{"label", name}, {"part", side}});
        const int from = second ? available() : 0, until = second ? stops() : available();
        for (int i = from; i < until; i++) {
            const TransferItem &item = _options.items[all[static_cast<size_t>(i)]];
            one.focused = i == focused_stop() ? i - from : one.focused;
            one.items.push_back({item.id, item.label, false});
        }
        one.total = until - from;
        one.changed = second && one.changed;        // What is chosen is the value
        one.now = second ? one.now : std::string();
        to.push_back(std::move(one));
    }
}

Result TransferList::perform(const std::string &which, const Operation &operation)
{
    const bool second = which == id() + "-chosen";
    const std::vector<size_t> all = order();
    const int from = second ? available() : 0, count = (second ? stops() : available()) - from, now = focused_stop() - from;
    const bool here = now >= 0 && now < count;
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = count ? moved_by(here ? now : -1, operation, count) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        stage()->turn_to(this, from + to);
        changed();
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (count == 0) {
        return Result::NoEffect;
    }
    for (int i = 0; i < count; i++) {
        const std::string item = _options.items[all[static_cast<size_t>(from + i)]].id;
        if (operation.option.empty() ? here && i == now : item == operation.option) {
            return !second && full() ? Result::NoEffect : (move(item), Result::Done);
        }
    }
    return Result::UnknownOption;
}

Ref<TransferList> transfer_list(lv_obj_t *parent, TransferListOptions options)
{
    return make_with<TransferList>(parent, std::move(options));
}

// --- TagField -----------------------------------------------------------------------------------------------------

TagField::TagField(lv_obj_t *parent, TagFieldOptions options) : Field(parent, options.id, options.label, "tags", options.width), _options(std::move(options))
{
}

std::vector<std::string> TagField::split(const std::string &text)
{
    std::vector<std::string> all;
    for (size_t from = 0; from <= text.size();) {
        const size_t to = LV_MIN(text.find(',', from), text.size());
        all.push_back(without_spaces(text.substr(from, to - from)));
        from = to + 1;
    }
    return all.size() == 1 && all[0].empty() ? std::vector<std::string>{} : all;
}

const char *TagField::problem(const std::vector<std::string> &tags) const
{
    for (size_t i = 0; i < tags.size(); i++) {
        if (tags[i].empty() || !letters::is_text(tags[i]) || tags[i].find(',') != std::string::npos) {
            return "not_text";
        }
        if (letters::count(tags[i]) > longest()) {
            return "too_long";
        }
        for (size_t j = 0; j < i; j++) {
            if (letters::upper(tags[j]) == letters::upper(tags[i])) {
                return "already_there";
            }
        }
    }
    return _options.most > 0 && static_cast<int>(tags.size()) > _options.most ? "too_many" : nullptr;
}

std::string TagField::text() const
{
    std::string all;
    for (const std::string &one : _options.tags) {
        all += (all.empty() ? "" : ", ") + one;
    }
    return all;
}

Reason TagField::why_it_wont() const
{
    const char *id = problem(_options.tags);
    return id ? because(id) : _options.tags.empty() && required() ? because("required") : Reason{};
}

Reason TagField::why_not(const std::string &text) const
{
    const std::vector<std::string> tags = split(text);
    const char *id = problem(tags);
    return id ? because(id) : tags.empty() && required() ? because("required") : Reason{};
}

// The dial stays with the tag that it is on. If that is gone it stays at the number, or on the place for another one if there are fewer
void TagField::have(std::vector<std::string> tags)
{
    const std::vector<std::string> before = ids();
    _options.tags = std::move(tags);
    resize();
    const std::vector<std::string> now = ids();
    stage()->rearranged(*this, [&](int stop) {
        if (stop >= static_cast<int>(before.size())) {
            return static_cast<int>(now.size());            // The place for another one
        }
        const auto at = std::find(now.begin(), now.end(), before[static_cast<size_t>(stop)]);
        return at == now.end() ? -1 : static_cast<int>(at - now.begin());
    });
}

bool TagField::set_tags(std::vector<std::string> tags)
{
    if (problem(tags) || (tags.empty() && required())) {
        return false;
    }
    have(std::move(tags));
    return true;
}

// Also those that won't do, as long as they are texts
void TagField::hold_value(const std::string &text)
{
    if (letters::is_text(text)) {
        std::vector<std::string> tags = split(text);
        tags.erase(std::remove(tags.begin(), tags.end(), std::string()), tags.end());
        have(std::move(tags));
    }
}

std::vector<std::string> TagField::ids() const
{
    std::vector<std::string> all(_options.tags.size());
    give_ids(all, _options.tags);
    return all;
}

bool TagField::put(std::vector<std::string> tags)
{
    if (const char *id = problem(tags)) {
        refuse(because(id));
        return false;
    }
    const std::vector<std::string> before = _options.tags;
    if (!set_tags(tags)) {                  // The last one of a field that has to have one goes all the same: it says so then
        have(std::move(tags));
    }
    if (_options.tags != before) {
        call(_options.on_change, _options.tags);
    }
    return true;
}

bool TagField::take(const std::string &text)
{
    return !why_not(text) && put(split(text));
}

bool TagField::add_draft()
{
    std::vector<std::string> tags = _options.tags;
    tags.push_back(without_spaces(_draft));
    if (!put(std::move(tags))) {
        return false;
    }
    _draft.clear();
    return true;
}

void TagField::take_away(size_t index)
{
    std::vector<std::string> tags = _options.tags;
    tags.erase(tags.begin() + static_cast<std::ptrdiff_t>(index));
    put(std::move(tags));
}

void TagField::activate(int stop)
{
    if (stop < static_cast<int>(_options.tags.size())) {
        take_away(static_cast<size_t>(stop));
    } else if (!_draft.empty()) {
        const Ref<TagField> self(this);
        if (add_draft() && self) {
            stage()->focus(this, stops() - 1);
        }
    } else if (!_sheet) {
        if (_options.most > 0 && static_cast<int>(_options.tags.size()) >= _options.most) {
            refuse(because("too_many"));
        } else {
            _sheet = open_keyboard(*this, *this, KeyLayout::Text, 0);
        }
    }
}

void TagField::enter(const std::string &letter)
{
    if (!can_type() || letter.empty()) {
        return;
    }
    forgive();
    if (!take_dial(stops() - 1)) {
        return;
    }
    if (letter == ",") {
        const Ref<TagField> self(this);
        if (!without_spaces(_draft).empty() && add_draft() && self) {
            stage()->focus(this, stops() - 1);
        }
    } else if (letters::is_text(letter)) {
        _draft += letter;
        resize();
    }
}

void TagField::erase()
{
    if (!can_type()) {
        return;
    }
    forgive();
    if (!_draft.empty()) {
        _draft = letters::remove(_draft, letters::count(_draft) - 1);
        resize();
    } else if (!_options.tags.empty()) {
        const Ref<TagField> self(this);
        take_away(_options.tags.size() - 1);
        if (self) {
            stage()->focus(this, stops() - 1);
        }
    }
}

void TagField::paste(const std::string &text)
{
    if (!can_type() || without_spaces(text).empty()) {
        return;
    }
    std::vector<std::string> tags = _options.tags;
    for (std::string &one : split(without_spaces(text))) {
        tags.push_back(std::move(one));
    }
    put(std::move(tags));
}

std::string TagField::note() const
{
    return _options.most > 0 ? word("digits_of", {{"n", std::to_string(_options.tags.size())}, {"all", std::to_string(_options.most)}}) : std::string();
}

std::vector<Field::Piece> TagField::pieces(bool) const
{
    std::vector<Piece> all;
    for (size_t i = 0; i < _options.tags.size(); i++) {
        all.push_back({_options.tags[i], static_cast<int>(i), 1, 0, false, false, 19, &icons::cross});
    }
    all.push_back({_draft.empty() ? (_options.tags.empty() ? word("add") : std::string()) : _draft + "_", static_cast<int>(_options.tags.size()), 1, 0, false, _draft.empty(), 19, _draft.empty() ? &icons::plus : nullptr});
    return all;
}

Extent TagField::measure(int width)
{
    return measure_wrapped(width);
}

void TagField::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    for (int i = 0; i < stops(); i++) {
        if (stop_box(i).contains(x, y)) {
            if (take_dial(i)) {
                activate(i);
            }
            return;
        }
    }
    stage()->tapped_beside();
}

void TagField::describe(std::vector<Affordance> &to) const
{
    Field::describe(to);
    const std::string name = label().empty() ? word("tags") : label();
    const auto part = [&](Kind kind, const char *ending, const char *id) {
        Affordance one = about(kind);
        one.id += ending;
        one.label = word("label_and_part", {{"label", name}, {"part", word(id)}});
        one.changed = false;                    // The first says so
        one.now.clear();
        return one;
    };
    to.push_back(part(Kind::Action, "-add", "part_add"));
    if (!_options.tags.empty()) {
        Affordance remove = part(Kind::Action, "-remove", "part_remove");
        remove.choose_from = id() + "-tags";
        to.push_back(std::move(remove));
        Affordance list = part(Kind::List, "-tags", "part_tags");
        const std::vector<std::string> all = ids();
        for (size_t i = 0; i < all.size(); i++) {
            list.items.push_back({all[i], _options.tags[i], false});
        }
        list.total = static_cast<int>(all.size());
        to.push_back(std::move(list));
    }
}

Result TagField::perform(const std::string &which, const Operation &operation)
{
    if (which == id()) {
        if (operation.op == Op::Invoke && operation.option.empty()) {
            stage()->turn_to(this, stops() - 1);
            return Result::Done;
        }
        return Field::perform(which, operation);
    }
    if (operation.op != Op::Invoke || which == id() + "-tags") {
        return Result::Unsupported;
    }
    if (which == id() + "-add") {               // One, and nothing that would be two
        std::vector<std::string> tags = _options.tags;
        tags.push_back(without_spaces(operation.option));
        if (problem(tags)) {
            return Result::BadArguments;
        }
        put(std::move(tags));
        return Result::Done;
    }
    const std::vector<std::string> all = ids();
    for (size_t i = 0; i < all.size(); i++) {
        if (all[i] == operation.option) {
            take_away(i);
            return Result::Done;
        }
    }
    return operation.option.empty() ? Result::BadArguments : Result::UnknownOption;
}

std::string TagField::typed_note() const
{
    std::vector<std::string> tags = _options.tags;
    tags.push_back(without_spaces(_draft));
    const char *id = _draft.empty() ? nullptr : problem(tags);
    return id ? because(id).words : std::string();
}

bool TagField::typed_fine() const
{
    std::vector<std::string> tags = _options.tags;
    tags.push_back(without_spaces(_draft));
    return _draft.empty() || !problem(tags);
}

void TagField::take_key(const std::string &key, int &caret)
{
    caret = LV_CLAMP(0, caret, letters::count(_draft));
    if (key == "delete") {
        if (caret > 0) {
            _draft = letters::remove(_draft, --caret);
        }
    } else if (letters::is_text(key) && key != "," && letters::count(_draft) < longest()) {
        _draft = letters::insert(_draft, caret++, key);
    }
    resize();
}

bool TagField::take_typed(const std::string &text)
{
    const std::string before = std::exchange(_draft, text);
    if (!typed_fine()) {
        _draft = before;
        return false;
    }
    resize();
    return true;
}

void TagField::take_done()
{
    if (!_draft.empty()) {
        add_draft();
    }
}

Ref<TagField> tag_field(lv_obj_t *parent, TagFieldOptions options)
{
    return make_field<TagField>(parent, std::move(options));
}

// --- ComboBox -----------------------------------------------------------------------------------------------------

ComboBox::ComboBox(lv_obj_t *parent, ComboBoxOptions options) : Opener(parent, options.id, options.label), _options(std::move(options))
{
    give_ids(_options.choices);
    _options.chosen = _options.chosen < count() ? _options.chosen : -1;
    set_width(_options.width);
}

void ComboBox::set_choices(std::vector<Choice> choices)
{
    give_ids(choices);
    const std::vector<Choice> before = std::exchange(_options.choices, std::move(choices));
    _options.chosen = same_in(_options.choices, before, _options.chosen);
    resize();
    changed();
    options_changed();
}

ListItem ComboBox::option(int index) const
{
    const Choice &choice = _options.choices[static_cast<size_t>(index)];
    return {.id = choice.id, .label = choice.label, .icon = choice.icon};
}

void ComboBox::choose(int index)
{
    index = index >= 0 && index < count() ? index : -1;
    if (index != _options.chosen) {
        _options.chosen = index;
        invalidate();
        changed();
    }
}

void ComboBox::picked(int index)
{
    if (index != _options.chosen) {
        choose(index);
        call(_options.on_change, index);
    }
}

// Under the field, so that rows don't show around it
class Cover final : public Component {
public:
    Cover(lv_obj_t *parent, int height) : Component(parent, "cover", {}), _high(height) {}

protected:
    Extent measure(int) override { return {theme().metrics.width, _high}; }
    void paint(Painter &p) override
    {
        const int soft = theme().metrics.tiny || theme().skin.one_bit() ? 0 : theme().px(20);
        p.rect({0, 0, bounds().w, bounds().h - soft}, 0, behind());
        if (soft) {
            p.fade({0, bounds().h - soft, bounds().w, soft}, behind(), Side::Top);
        }
    }
    int reach() const override { return 0; }

private:
    int _high;
};

void ComboBox::opened(Chooser &chooser)
{
    SearchFieldOptions find;
    const Ref<List> rows = chooser.list();
    const bool tiny = theme().metrics.tiny;
    find.id = id() + "-find";
    find.list = rows;
    find.width = tiny ? theme().metrics.column() : LV_MIN(theme().metrics.column(), theme().px(270));
    find.on_done = [rows](const std::string &) {
        if (rows && rows->count() == 1) {
            rows->next_part();                  // Picks it
        }
    };
    find.placeholder = label();                 // What it is for, as there is no title
    const int top = tiny ? 0 : theme().px(theme().metrics.round ? 26 : 10);
    const int high = sizes::FIELD_HEAD.of(theme()) + LV_MAX(theme().control(Size::Medium), theme().px(tiny ? 0 : 56));
    lv_obj_set_pos(make<Cover>(chooser.obj(), top + high + (tiny ? 1 : theme().px(24)))->obj(), 0, 0);
    const Ref<SearchField> field = search_field(chooser.obj(), std::move(find));
    lv_obj_align(field->obj(), LV_ALIGN_TOP_MID, 0, top);
}

Extent ComboBox::measure(int width)
{
    const Theme &t = theme();
    return {width == NATURAL ? t.metrics.column() : width, t.metrics.tiny ? t.control(Size::Medium) : LV_MAX(t.control(Size::Medium), label().empty() ? 0 : t.fonts.small.cap + t.body().cap + t.px(46))};
}

int ComboBox::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(bounds().h), theme().px(24));
}

void ComboBox::paint(Painter &p)
{
    const bool some = _options.chosen >= 0;
    const Choice none;
    const std::string hint = _options.hint == ComboBoxOptions().hint ? word("choose") : _options.hint;
    paint_opener(p, bounds(), stop_radius(0), label(), some ? _options.choices[static_cast<size_t>(_options.chosen)].label : hint, some, some ? _options.choices[static_cast<size_t>(_options.chosen)].icon : nullptr, icons::search, state(), behind());
}

Ref<ComboBox> combo_box(lv_obj_t *parent, ComboBoxOptions options)
{
    return make_with<ComboBox>(parent, std::move(options));
}

// --- Stepper ------------------------------------------------------------------------------------------------------

Stepper::Stepper(lv_obj_t *parent, StepperOptions options) : Component(parent, options.id, options.label), _options(std::move(options))
{
    give_ids(_options.units);
    for (Unit &one : _options.units) {              // One that isn't a unit is the first one
        one.factor = std::isfinite(one.factor) && one.factor != 0 ? one.factor : 1;
        one.offset = std::isfinite(one.offset) ? one.offset : 0, one.step = std::isfinite(one.step) ? one.step : 0;
    }
    _options.min = std::isfinite(_options.min) ? _options.min : 0, _options.max = std::isfinite(_options.max) ? LV_MAX(_options.min, _options.max) : _options.min;
    _options.step = std::isfinite(_options.step) ? _options.step : 1;
    if (_options.value) {
        _options.value = within(_options.min, *_options.value, _options.max, _options.min);
    }
    set_unit(_options.unit);
    set_width(_options.width);
    set_touchable(true);
}

const Unit &Stepper::unit_now() const
{
    static const Unit none;
    return _options.units.empty() ? none : _options.units[static_cast<size_t>(_unit)];
}

float Stepper::step() const
{
    return unit_now().step > 0 ? unit_now().step : _options.step > 0 ? _options.step : 1;
}

void Stepper::set_value(float value)
{
    if (std::isfinite(value) && (!known() || LV_CLAMP(_options.min, value, _options.max) != this->value())) {      // What isn't a number changes nothing
        _options.value = LV_CLAMP(_options.min, value, _options.max);
        invalidate();
        changed();
    }
}

void Stepper::set_unknown()
{
    if (known()) {
        _options.value = Maybe();
        invalidate();
        changed();
    }
}

void Stepper::set_must_reach(bool must)
{
    if (must != _options.must_reach) {
        _options.must_reach = must;
        changed();
    }
}

std::string Stepper::reads() const
{
    return known() ? std::string() : label().empty() ? word("not_known") : word("label_and_value", {{"label", label()}, {"value", word("not_known")}});
}

bool Stepper::set_unit(const std::string &id)
{
    for (size_t i = 0; i < _options.units.size(); i++) {
        if (_options.units[i].id == id) {
            _unit = static_cast<int>(i);
            invalidate();
            changed();
            return true;
        }
    }
    return false;
}

bool Stepper::put(float shown)
{
    const bool was_known = known();
    const float before = value();
    set_value(units::to_base(shown, unit_now()));
    if (known() == was_known && value() == before) {
        return false;
    }
    call(_options.on_change, value(), unit());
    return true;
}

bool Stepper::nudge(int steps)
{
    return steps && known() && put(units::stepped(shown(), step(), steps));
}

void Stepper::show_unit(int index)
{
    if (index != _unit) {
        set_unit(_options.units[static_cast<size_t>(index)].id);
        call(_options.on_change, known() ? value() : NAN, unit());
    }
}

void Stepper::turned(int steps)
{
    if (_on_unit) {
        show_unit(around(_unit + steps % static_cast<int>(_options.units.size()), static_cast<int>(_options.units.size())));
    } else {
        nudge(LV_CLAMP(-1000000, steps, 1000000));
    }
}

bool Stepper::next_part()
{
    if (_on_unit || _options.units.size() < 2) {
        return false;
    }
    _on_unit = true;
    return true;
}

std::string Stepper::words() const
{
    return known() ? number_text(shown(), step()) : "--";
}

int Stepper::head() const
{
    return label().empty() ? 0 : sizes::HEAD.of(theme());
}

Box Stepper::stop_box(int) const
{
    return {0, head(), bounds().w, bounds().h - head()};
}

int Stepper::stop_radius(int) const
{
    return LV_MIN(theme().control_radius(stop_box(0).h), theme().px(32));
}

int Stepper::unit_width() const
{
    int wide = 0;
    for (const Unit &one : _options.units) {
        wide = LV_MAX(wide, text_width(theme().body(), one.label));
    }
    return wide ? wide + (theme().metrics.tiny ? 4 : theme().px(24)) : 0;
}

Extent Stepper::measure(int width)
{
    const Theme &t = theme();
    if (width == NATURAL) {
        width = LV_MIN(2 * t.control(Size::Medium) + unit_width() + (t.metrics.tiny ? 30 : t.px(110)), t.metrics.column());
    }
    return {width, head() + t.control(Size::Medium)};
}

void Stepper::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const bool tiny = t.metrics.tiny;
    const Box box = stop_box(0);
    p.text(t.body(), label(), {tiny ? 0 : t.px(4), 0, bounds().w, head()}, Align::Left, readable(colors.background.on, behind()));
    Look around = control_look(t, t.skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, behind());
    around.deep = false;
    p.box(box, stop_radius(0), around);
    const uint32_t ground = around.filled ? around.fill : behind();
    for (const bool more : {false, true}) {
        const bool possible = known() && (more ? value() < _options.max : value() > _options.min);
        p.icon(more ? icons::plus : icons::minus, more ? box.right() - box.h / 2 : box.x + box.h / 2, box.cy(), t.icon(Size::Small), possible ? readable(t.skin.one_bit() ? 0xFFFFFF : colors.primary.color, ground, 3) : no_further(around.ink, t, ground), 1.4f);
    }
    // The number and its unit stand in the middle together
    const int unit = unit_width(), number = LV_MIN(text_width(t.fonts.title, words()) + 1, box.w - 2 * box.h - unit), from = box.x + (box.w - number - unit) / 2;
    p.text(t.fonts.title, words(), {from, box.y, number, box.h}, Align::Center, held() && !_on_unit ? readable(colors.primary.color, ground) : around.ink);
    if (unit) {
        const int high = tiny ? box.h - 2 : t.px(38);
        const Box place = {from + number + (tiny ? 2 : t.px(6)), box.cy() - high / 2, unit - (tiny ? 2 : t.px(6)), high};
        uint32_t ink = readable(colors.muted, ground);
        if (held() && _on_unit) {
            Look look = control_look(t, Variant::Solid, Tone::Primary, 0, ground);
            look.deep = look.shines = false;
            p.box(place, t.control_radius(high), look);
            ink = look.ink;
        } else if (_options.units.size() > 1 && !tiny) {        // It can be changed
            p.frame(place, t.control_radius(high), readable(colors.outline, ground, 1.5f), LV_MAX(1, t.px(2)));
        }
        p.text(t.body(), unit_now().label, place, Align::Center, ink);
    }
}

void Stepper::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    const Box box = stop_box(0);
    if (!box.contains(x, y)) {
        stage()->tapped_beside();
        return;
    }
    const int unit = unit_width(), number = LV_MIN(text_width(theme().fonts.title, words()) + 1, box.w - 2 * box.h - unit), from = box.x + (box.w - number - unit) / 2;
    if (!take_dial(0, true)) {
        return;
    }
    if (x < box.x + box.h || x >= box.right() - box.h) {
        nudge(x < box.x + box.h ? -1 : 1);
    } else if (_options.units.size() > 1 && x >= from + number && x < from + number + unit) {
        show_unit(around(_unit + 1, static_cast<int>(_options.units.size())));
    }
}

void Stepper::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Range);
    one.value = units::stepped(shown(), step() / 1000, 0);
    one.min = units::from_base(_options.min, unit_now());
    one.max = units::from_base(_options.max, unit_now());
    if (one.min > one.max) {                    // A unit that counts the other way
        std::swap(one.min, one.max);
    }
    one.step = step();
    one.unit = unit_now().label;
    one.unknown = !known();
    one.must_reach = _options.must_reach;
    to.push_back(std::move(one));
    if (_options.units.size() > 1) {
        Affordance list = about(Kind::List);
        list.id += "-unit";
        list.label = label().empty() ? word("unit") : word("label_and_part", {{"label", label()}, {"part", word("part_unit")}});
        list.changed = false;                   // It is only how the value is shown
        list.now.clear();
        for (size_t i = 0; i < _options.units.size(); i++) {
            list.items.push_back({_options.units[i].id, _options.units[i].label, static_cast<int>(i) == _unit});
        }
        list.total = static_cast<int>(list.items.size());
        list.focused = _unit;
        list.sets = true;
        to.push_back(std::move(list));
    }
}

Result Stepper::perform(const std::string &which, const Operation &operation)
{
    if (which == id()) {
        if (operation.op == Op::Nudge) {
            return nudge(operation.delta) ? Result::Done : Result::NoEffect;
        }
        if (operation.op != Op::Set) {
            return Result::Unsupported;
        }
        if (!operation.option.empty()) {
            return Result::BadArguments;
        }
        put(units::stepped(units::stepped(operation.value, step(), 0), step() / 1000, 0));
        return Result::Done;
    }
    const int count = static_cast<int>(_options.units.size());
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = moved_by(_unit, operation, count);
        if (to < 0) {
            return Result::BadArguments;
        }
        show_unit(to);
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    for (int i = 0; i < count; i++) {
        if (operation.option.empty() ? i == _unit : _options.units[static_cast<size_t>(i)].id == operation.option) {
            show_unit(i);
            return Result::Done;
        }
    }
    return Result::UnknownOption;
}

Ref<Stepper> stepper(lv_obj_t *parent, StepperOptions options)
{
    return make_with<Stepper>(parent, std::move(options));
}

// --- PinPad -------------------------------------------------------------------------------------------------------

static KeypadOptions keypad_of(const PinPadOptions &options)
{
    KeypadOptions keys;
    keys.label = options.label;
    keys.id = id_or(options.id, options.label, "pin");
    keys.digits = LV_CLAMP(1, options.digits, 12);
    keys.on_done = options.on_done;
    return keys;
}

PinPad::PinPad(lv_obj_t *parent, PinPadOptions options) : Keypad(parent, keypad_of(options)), _tries(LV_MAX(0, options.tries)), _on_locked(std::move(options.on_locked))
{
}

std::string PinPad::says() const
{
    return is_locked() ? because("locked").words : _wrong_ones && _tries ? word("tries_left", {{"n", std::to_string(tries_left())}}) : std::string();
}

void PinPad::activate(int stop)
{
    if (!is_locked()) {
        Keypad::activate(stop);
    }
}

void PinPad::wrong()
{
    if (is_locked()) {
        return;
    }
    _wrong_ones += _tries > 0 ? 1 : 0;
    Keypad::wrong();
    changed();
    if (is_locked()) {
        call(_on_locked);
    }
}

void PinPad::right()
{
    _wrong_ones = 0;
    clear();
    changed();
}

void PinPad::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::Action);
    one.label = label().empty() ? word("pin") : label();
    if (is_locked() && one.enabled) {
        one.enabled = false;
        one.why_disabled = because("locked").words;
    }
    to.push_back(std::move(one));
}

// Others can lead somebody to it, and that is all
Result PinPad::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        stage()->turn_to(this, 0);
    }
    return can;
}

Ref<PinPad> pin_pad(lv_obj_t *parent, PinPadOptions options)
{
    return make_with<PinPad>(parent, std::move(options));
}

} // namespace arx
