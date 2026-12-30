// Draws what the renderer of A2UI says is on a surface. It keeps each component that is still there, so that a caret, a list that somebody is in and what the dial holds stay as they are
#include <map>
#include "a2ui_make.hpp"
#include "a2ui_words.hpp"

namespace arx::a2ui {

class Drawing {
public:
    Drawing(std::shared_ptr<Engine> engine, std::string surface, lv_obj_t *in, const Theme &theme) : _engine(std::move(engine)), _surface(std::move(surface)), _theme(theme)
    {
        _in = in;
        _listener = _engine->listen([this] { follow(); });
        follow();
    }
    ~Drawing()
    {
        _engine->forget(_listener);
        clear();
    }
    Stage *stage() const { return _stage.get(); }

private:
    struct Piece {
        const Entry *entry = nullptr;
        Ref<Component> one{};
        Inside box{};                           // Of a row or a column, which are no components
        std::shared_ptr<Wire> wire{};
        std::vector<Component *> points{};      // Those that it was made with. Only to see whether they are others now
        std::vector<std::unique_ptr<Piece>> children{};
        std::vector<std::pair<lv_obj_t *, std::vector<std::unique_ptr<Piece>>>> pages{};
        lv_obj_t *obj() const { return one ? one->obj() : box; }
    };
    using Pieces = std::vector<std::unique_ptr<Piece>>;

    void clear()
    {
        _pieces.clear();
        if (_root) {
            lv_obj_delete(_root);
        }
        _entries.reset();
        _made = 0;
    }

    // Something is another by now. What it leads to may be more of that, which is seen to afterwards
    void follow()
    {
        if (std::exchange(_following, true)) {
            _again = true;
            return;
        }
        const std::shared_ptr<Engine> engine = _engine;         // What is told in the end may take this away
        engine->hold();
        do {
            _again = false;
            const Engine::Drawn now = _engine->drawn(_surface);
            if (now.made != _made) {
                clear();
                if (now.made && _in) {
                    begin(now.made);
                }
            }
            if (_root && now.entries != _entries) {
                const std::shared_ptr<const Entries> before = std::exchange(_entries, now.entries);     // The pieces still refer into it
                const Ref<Stage> stage = _stage;
                stage->nobody_asked(!_engine->by_person());
                _late.clear();
                _moved = false;
                _others = std::exchange(_pictures, now.pictures) != now.pictures;
                lay(_pieces, *_entries, _root);
                late();
                if (stage && _moved) {
                    std::vector<Component *> all;
                    each_component(_pieces, all);
                    stage->in_order(all);
                }
                if (stage) {
                    stage->nobody_asked(false);
                    stage->changed();
                }
            }
        } while (_again);
        _following = false;
        engine->release();
    }

    void begin(uint32_t made)
    {
        _made = made;
        _root = plain(_in);
        lv_obj_set_size(_root, _theme.metrics.width, _theme.metrics.height);
        _stage = Stage::create(_root, _theme);
        _stage->registry().set_boot(_engine->app().boot + (_engine->app().boot.empty() ? "" : "-") + "s" + std::to_string(made));       // Another key than any surface before had
        _stage->new_page();                     // It is one page for as long as it is there
    }

    static bool fits(const Piece &piece, const Entry &entry) { return piece.entry->teller.key == entry.teller.key && piece.entry->component == entry.component; }

    // Makes `pieces` what `entries` say, in their order
    void lay(Pieces &pieces, const Entries &entries, lv_obj_t *in)
    {
        Pieces before = std::exchange(pieces, {});
        for (const Entry &entry : entries) {
            const auto found = std::find_if(before.begin(), before.end(), [&](const std::unique_ptr<Piece> &one) { return one && fits(*one, entry); });
            pieces.push_back(found == before.end() ? nullptr : std::move(*found));
        }
        for (std::unique_ptr<Piece> &one : before) {        // First, as their ids are free then
            if (one) {
                remove(*one);
            }
        }
        before.clear();
        int32_t place = 0;
        for (size_t i = 0; i < entries.size() && in; i++) {
            std::unique_ptr<Piece> &one = pieces[i];
            if (!one) {
                one = std::make_unique<Piece>();
                _moved = true;                  // Behind what is there. Or it is all new, which takes no time to see
                make(*one, entries[i], in);
            } else {
                change(*one, entries[i], in);
            }
            lv_obj_t *obj = one->obj();
            const Kind *kind = component_named(entries[i].component);
            if (obj && !(kind && kind->is(OVER))) {
                if (lv_obj_get_parent(obj) == in && lv_obj_get_index(obj) != place) {
                    lv_obj_move_to_index(obj, place);
                    _moved = true;
                }
                place++;
            }
        }
    }

    static void each_component(const Pieces &pieces, std::vector<Component *> &all)
    {
        for (const std::unique_ptr<Piece> &one : pieces) {
            if (one && one->one) {
                all.push_back(one->one.get());
            }
            if (one) {
                each_component(one->children, all);
                for (const auto &page : one->pages) {
                    each_component(page.second, all);
                }
            }
        }
    }

    static void remove(Piece &piece)
    {
        const Kind *kind = component_named(piece.entry->component);
        const std::string name = piece.entry->component;
        if (piece.one && kind && kind->is(OVER) && name != "toast" && name != "hint") {
            Overlay &over = static_cast<Overlay &>(*piece.one);
            over.on_closed({});                 // Nobody closed it
            over.close();
        } else if (piece.one) {
            piece.one->remove();
        } else if (piece.box) {
            lv_obj_delete(piece.box);
        }
    }

    Component *where(const std::string &key) const { return find(_pieces, key); }
    static Component *find(const Pieces &pieces, const std::string &key)
    {
        for (const std::unique_ptr<Piece> &one : pieces) {
            if (one && one->entry->teller.key == key) {
                return one->one.get();
            }
            Component *found = one ? find(one->children, key) : nullptr;
            for (size_t i = 0; one && !found && i < one->pages.size(); i++) {
                found = find(one->pages[i].second, key);
            }
            if (found) {
                return found;
            }
        }
        return nullptr;
    }

    void make(Piece &piece, const Entry &entry, lv_obj_t *in)
    {
        piece.entry = &entry;
        piece.children.clear(), piece.pages.clear(), piece.points.clear();
        if (entry.component == "in_a_row" || entry.component == "in_a_column") {
            piece.box = entry.component == "in_a_row" ? in_a_row(in) : in_a_column(in);
            lay(piece.children, entry.children, piece.box);
            return;
        }
        const Kind *kind = component_named(entry.component);
        if (!kind || !_stage) {
            return;
        }
        piece.wire = std::make_shared<Wire>(Wire{_engine, entry.teller});
        Maker maker(*_stage, in, entry.options, piece.wire, _engine->app());
        for (const auto &[option, key] : entry.points) {
            Component *to = where(key);
            piece.points.push_back(to);
            maker.points.emplace_back(option, to);
            if (!to) {
                _late.push_back(entry.teller.key);      // It comes after this one
            }
        }
        JsonValue options;
        if (entry.validates) {
            options = entry.options;
            options.add("validate", true);
            Maker with(*_stage, in, options, piece.wire, _engine->app());
            piece.one = make_component(*kind, with, entry.called);
        } else {
            piece.one = make_component(*kind, maker, entry.called);
        }
        if (!piece.one) {
            return;
        }
        if (in == _root && !kind->is(OVER) && entry.component != "page" && entry.component != "list") {
            lv_obj_center(piece.one->obj());
        }
        into(piece, entry, *kind);
    }

    // What is in it
    void into(Piece &piece, const Entry &entry, const Kind &kind)
    {
        if (!entry.children.empty() || !piece.children.empty()) {
            lay(piece.children, entry.children, content_of(kind, *piece.one));
        }
        for (size_t i = 0; i < entry.pages.size() && piece.one; i++) {
            if (i >= piece.pages.size()) {
                piece.pages.emplace_back(static_cast<Carousel &>(*piece.one).add_page(entry.pages[i].label), Pieces());
            }
            lay(piece.pages[i].second, entry.pages[i].children, piece.pages[i].first);
        }
    }

    static std::vector<std::string> differences(const JsonValue &before, const JsonValue &now)
    {
        std::vector<std::string> all;
        for (const auto &[name, value] : now.members) {
            const JsonValue *was = before.find(name);
            if (!was || !same(*was, value)) {
                all.push_back(name);
            }
        }
        for (const auto &one : before.members) {
            if (!now.find(one.first)) {
                all.push_back(one.first);
            }
        }
        return all;
    }

    void change(Piece &piece, const Entry &entry, lv_obj_t *in)
    {
        const Entry &was = *piece.entry;
        if (piece.box || !piece.wire) {
            piece.entry = &entry;
            if (piece.box) {
                lay(piece.children, entry.children, piece.box);
            }
            return;
        }
        const Kind &kind = *component_named(entry.component);
        std::vector<std::string> changes = differences(was.options, entry.options);
        if (_others && entry.options.find("picture")) {
            changes.push_back("picture");
        }
        const bool anew = entry.teller.said != was.teller.said;
        const bool others = [&] {
            for (size_t i = 0; i < entry.points.size(); i++) {
                if (i >= piece.points.size() || where(entry.points[i].second) != piece.points[i]) {
                    return true;
                }
            }
            return false;
        }();
        bool labels = entry.pages.size() < was.pages.size();
        for (size_t i = 0; i < was.pages.size() && !labels; i++) {
            labels = entry.pages[i].label != was.pages[i].label;
        }
        if (!piece.one) {
            if (changes.empty() && !anew && !others) {
                piece.entry = &entry;           // A notice that went away by itself doesn't come again
                piece.wire->teller = entry.teller;
                return;
            }
        } else if (!others && !labels && entry.validates == was.validates && entry.called.empty() == was.called.empty()) {
            if (const Engine::Shows *shows = _engine->shows(entry.teller)) {
                for (const auto &[option, value] : shows->options) {
                    changes.erase(std::remove(changes.begin(), changes.end(), option), changes.end());
                    const JsonValue *now = entry.options.find(option);
                    if (value ? !now || !same(*now, *value) : shows->failed) {
                        changes.push_back(option);
                    }
                }
            }
            piece.wire->teller = entry.teller;
            Maker maker(*_stage, in, entry.options, piece.wire, _engine->app());
            // What the agent says no more is as it is without. Only one that is made without knows how that is. One with others in it stays, or whoever is in those would be thrown out
            if (kind.inside == Holds::None && std::any_of(was.options.members.begin(), was.options.members.end(), [&](const auto &one) { return !entry.options.find(one.first); })) {
                changes.emplace_back("");
            }
            maker.changes = std::move(changes);
            const JsonValue *lines = entry.options.find("lines"), *before = was.options.find("lines");
            if (lines && before && before->items.size() <= lines->items.size() && std::equal(before->items.begin(), before->items.end(), lines->items.begin(), same)) {
                maker.lines_there = static_cast<int>(before->items.size());
            }
            const Ref<Component> one = piece.one;
            if ((maker.changes.empty() && entry.called == was.called) || change_component(kind, maker, *one, entry.called)) {
                piece.entry = &entry;
                if (piece.one) {
                    into(piece, entry, kind);
                }
                return;
            }
        }
        again(piece, entry, in);
    }

    // Another one in its place. The dial stays there
    void again(Piece &piece, const Entry &entry, lv_obj_t *in)
    {
        const bool focused = piece.one && _stage->focused() == piece.one.get(), held = focused && _stage->held();
        _moved = true;
        const int stop = focused ? _stage->focused_stop() : 0;
        const int32_t place = piece.obj() ? lv_obj_get_index(piece.obj()) : -1;
        remove(piece);
        make(piece, entry, in);
        if (piece.obj() && place >= 0 && lv_obj_get_parent(piece.obj()) == in) {
            lv_obj_move_to_index(piece.obj(), place);
        }
        if (focused && piece.one && piece.one->stops() > 0) {
            _stage->focus(piece.one.get(), LV_MIN(stop, piece.one->stops() - 1), held);
        }
    }

    // Those that name a component which came after them
    void late()
    {
        const std::function<void(Pieces &)> look = [&](Pieces &pieces) {
            for (const std::unique_ptr<Piece> &one : pieces) {
                if (!one) {
                    continue;
                }
                if (std::find(_late.begin(), _late.end(), one->entry->teller.key) != _late.end() && std::all_of(one->entry->points.begin(), one->entry->points.end(), [&](const auto &point) { return where(point.second); })) {
                    again(*one, *one->entry, one->obj() ? lv_obj_get_parent(one->obj()) : static_cast<lv_obj_t *>(_root));
                }
                look(one->children);
                for (auto &page : one->pages) {
                    look(page.second);
                }
            }
        };
        if (!_late.empty()) {
            look(_pieces);
        }
    }

    const std::shared_ptr<Engine> _engine;
    const std::string _surface;
    Theme _theme;
    Inside _in, _root;
    Ref<Stage> _stage;
    uint32_t _made = 0;
    std::shared_ptr<const Entries> _entries;
    Pieces _pieces;
    std::vector<std::string> _late;
    int _listener = 0, _pictures = 0;
    bool _following = false, _again = false, _others = false, _moved = false;
};

// --- What an app has ----------------------------------------------------------------------------------------------

Renderer::Renderer(App app) : _engine(std::make_shared<Engine>(std::move(app))) {}
Renderer::~Renderer() { _engine->close(); }
void Renderer::receive(const std::string &message) { _engine->receive(message); }
std::vector<std::string> Renderer::surfaces() const { return _engine->surfaces(); }
void Renderer::on_change(std::function<void()> told) { _engine->listen(std::move(told)); }
void Renderer::pictures_changed() { _engine->pictures_changed(); }
size_t Renderer::bytes(const std::string &surface) const { return _engine->bytes(surface); }

std::string Renderer::capabilities()
{
    JsonValue ids = JsonValue::list(), version = JsonValue::object(), all = JsonValue::object();
    ids.items = {JsonValue(catalog::ARXENAL), JsonValue(catalog::BASIC)};
    return compact(all.add("1.0", version.add("supportedCatalogIds", std::move(ids))));
}

std::string Renderer::shown(const std::string &surface) const
{
    const Engine::Drawn now = _engine->drawn(surface);
    return !now.made ? std::string() : compact(to_json(*now.entries, [this](const Entry &one) {
        const JsonValue *value = one.options.find("value");
        return _engine->validate(one.teller, value ? value->text : std::string());
    }));
}

View::View(Renderer &renderer, std::string surface, lv_obj_t *in, const Theme &theme) : _drawing(std::make_unique<Drawing>(renderer._engine, std::move(surface), in, theme)) {}
View::~View() = default;
Stage *View::stage() const { return _drawing->stage(); }

} // namespace arx::a2ui
