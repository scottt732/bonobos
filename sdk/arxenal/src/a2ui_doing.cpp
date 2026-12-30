// What a person does on a surface of an agent: what that changes, and what the agent hears of it
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "a2ui_engine.hpp"
#include "a2ui_words.hpp"

namespace arx::a2ui {

using Is = JsonValue::Kind;

static const JsonValue *binding(const JsonValue *raw)
{
    const JsonValue *path = raw ? raw->find("@path") : nullptr;
    return path && path->is(Is::Text) ? path : nullptr;
}

static const JsonValue &told_as(const std::vector<std::pair<std::string, JsonValue>> &all, const char *name)
{
    static const JsonValue NOTHING;
    for (const auto &[key, value] : all) {
        if (name && key == name) {
            return value;
        }
    }
    return NOTHING;
}

// Names as A2UI has them, also in records
static JsonValue as_agent(const JsonValue &value)
{
    JsonValue all = value;
    for (JsonValue &one : all.items) {
        one = as_agent(one);
    }
    for (auto &[name, one] : all.members) {
        name = camel(name);
        one = as_agent(one);
    }
    return all;
}

const Engine::Shows *Engine::shows(const Teller &teller) const { return _shows.made == teller.made && _shows.key == teller.key ? &_shows : nullptr; }

Verdict Engine::validate(const Teller &teller, const std::string &text)
{
    const std::string key = std::to_string(teller.made) + " " + teller.key;
    const auto known = _verdicts.find(key);
    if (known != _verdicts.end() && known->second.first == text) {
        return known->second.second;
    }
    // Each question has all of it, or what one field is told would go by how much others had asked
    const Room room = _room, typed = _typed_room;
    fill_room();
    const Verdict found = look_at(teller, text);
    _room = room, _typed_room = typed;
    _verdicts[key] = {text, found};
    return found;
}

Verdict Engine::look_at(const Teller &teller, const std::string &text)
{
    for (const auto &surface : _surfaces) {
        const auto one = surface->made == teller.made ? surface->shown.find(teller.key) : surface->shown.end();
        if (one == surface->shown.end()) {
            continue;
        }
        const Said &said = surface->components.at(one->second.id);
        const JsonValue *path = binding(said.raw.find("value"));
        Way way;
        if (!path || !way_to(path->text, one->second.scope, way)) {
            return check(said, one->second, *surface, nullptr);
        }
        const std::string place = path_of(way);
        const JsonValue value(text);
        return check(said, one->second, *surface, nullptr, &place, &value);
    }
    return {};
}

void Engine::tell(const Teller &teller, const std::string &call, const JsonValue &args, bool shows)
{
    const size_t part = teller.key.find('#');
    const Teller to = teller;                       // What comes of it may change the one that this is of
    tell_one(to.made, to.key.substr(0, part), to.said, part == std::string::npos ? std::string() : to.key.substr(part + 1), call, args, shows);
    if (!to.opens.empty()) {
        const size_t slash = to.opens.find('/');
        for (const auto &surface : _surfaces) {     // Its event may have changed everything
            const auto modal = surface->made == to.made ? surface->components.find(to.opens.substr(0, slash)) : surface->components.end();
            if (modal != surface->components.end()) {
                tell_one(to.made, to.opens, modal->second.said, "open", "on_press", JsonValue::list(), false);
                return;
            }
        }
    }
}

// Does something for a person, and nothing if what they had before them isn't there any more. One that they just closed may still tell what they closed it with
void Engine::tell_one(uint32_t made, const std::string &key, uint32_t said, const std::string &part, const std::string &call, const JsonValue &args, bool shows)
{
    const auto surface = std::find_if(_surfaces.begin(), _surfaces.end(), [&](const auto &one) { return one->made == made; });
    if (_closed || surface == _surfaces.end()) {
        return;
    }
    Surface &on = **surface;
    const auto found = on.shown.find(key);
    if (found == on.shown.end() || found->second.said != said) {
        return;
    }
    const auto component = on.components.find(found->second.id);
    if (component == on.components.end() || component->second.said != said) {
        return;
    }
    _by_person = true;
    fill_room();
    const Shown one = found->second;
    const Shows before = std::exchange(_shows, {shows ? made : 0, part.empty() ? key : key + "#" + part, {}, false});
    const Doing doing{on, component->second, one};
    component->second.catalog == Catalog::Ours ? tell_ours(doing, call, args) : tell_basic(doing, part, args);
    make(on);
    settled();
    _shows = before;
}

// Keeps what a person changed: in the data where the agent bound it to that, and else here
void Engine::keep(const Doing &doing, const std::string &option, const JsonValue *raw, JsonValue value)
{
    if (const JsonValue *path = binding(raw)) {
        if (!put_data(doing.surface, path->text, doing.one.scope, as_agent(value))) {
            _shows.failed = true;
        }
        return;
    }
    Own &own = doing.surface.own[doing.one.key];
    const auto there = std::find_if(own.begin(), own.end(), [&](const auto &one) { return one.first == option; });
    if (there != own.end()) {
        there->second = std::move(value);
    } else {
        own.emplace_back(option, std::move(value));
    }
}

// The records of a list as they are shown, or the texts. `places`: where each is in what the agent said
std::vector<JsonValue> Engine::now(const Doing &doing, const std::string &option, std::vector<int> &places)
{
    const Property *property = option_of(*doing.said.kind, option);
    if (!property) {
        return {};
    }
    Making making{doing.surface};
    if (const JsonValue *kept = own_of(doing.surface, doing.one.key, option)) {
        return kept->items;
    }
    std::optional<JsonValue> found = value(doing.said.raw.find(property->key), *property, "", option, doing.one, making, false, Sees::Nothing, &places);
    const auto own = doing.surface.own.find(doing.one.key);
    if (own != doing.surface.own.end() && property->type == Type::Records) {
        with_own(found, option, own->second, places);
    }
    return found ? std::move(found->items) : std::vector<JsonValue>();
}

// `fader`: they are those of a surface, which have a name of their own if nobody gave one
static std::vector<std::string> ids_of(const std::vector<JsonValue> &records, bool fader = false)
{
    std::vector<std::string> ids, labels;
    for (const JsonValue &one : records) {
        const JsonValue *id = one.find("id"), *label = one.find("label");
        ids.push_back(id ? id->text : std::string());
        labels.push_back(label ? label->text : std::string());
        if (fader && ids.back().empty() && make_id(labels.back()).empty()) {
            ids.back() = "fader-" + std::to_string(ids.size());
        }
    }
    give_ids(ids, labels);
    return ids;
}

void Engine::write(const Doing &doing, const Write &write, const Arguments &told)
{
    const JsonValue &raw = doing.said.raw;
    const auto place_of = [](const std::vector<int> &places, size_t at) { return at < places.size() ? places[at] : static_cast<int>(at); };
    std::vector<int> places;
    if (write.option_named_by) {
        const std::string option = as_text(told_as(told, write.option_named_by));
        if (option_of(*doing.said.kind, option)) {
            _shows.options.emplace_back(option, told_as(told, write.value));
            keep(doing, option, raw.find(camel(option)), told_as(told, write.value));
        }
    } else if (write.toggles) {
        const std::string id = as_text(told_as(told, write.toggles_id));
        JsonValue all = JsonValue::list();
        for (JsonValue &one : now(doing, write.toggles, places)) {
            if (as_text(one) != id) {
                all.items.push_back(std::move(one));
            }
        }
        if (is_yes(told_as(told, write.toggles_in))) {
            all.items.push_back(id);
        }
        _shows.options.emplace_back(write.toggles, std::nullopt);
        keep(doing, write.toggles, raw.find(camel(write.toggles)), std::move(all));
    } else if (write.orders) {
        const JsonValue *bound = raw.find(camel(write.orders));
        const std::vector<JsonValue> now = this->now(doing, write.orders, places);
        const std::vector<std::string> ids = ids_of(now);
        const JsonValue *path = binding(bound);
        JsonValue all = JsonValue::list();
        for (const JsonValue &id : told_as(told, write.orders_ids).items) {
            const size_t at = static_cast<size_t>(std::find(ids.begin(), ids.end(), as_text(id)) - ids.begin());
            if (at >= now.size()) {
                continue;
            }
            JsonValue one = now[at];
            Way way;
            if (path && way_to(path->text + "/" + std::to_string(place_of(places, at)), doing.one.scope, way)) {    // Each keeps all that it has, also what is no option
                const JsonValue *there = look_up(doing.surface.data, way);
                one = there ? *there : one;
            }
            one.at("id") = id;
            all.items.push_back(std::move(one));
        }
        _shows.options.emplace_back(write.orders, std::nullopt);
        if (path) {
            // As it is: these are the things of the data themselves, whose names aren't the kit's
            _shows.failed = !put_data(doing.surface, path->text, doing.one.scope, std::move(all)) || _shows.failed;
        } else {
            keep(doing, write.orders, nullptr, std::move(all));
        }
    } else if (write.into) {
        const std::vector<JsonValue> now = this->now(doing, write.into, places);
        const std::vector<std::string> ids = write.where && std::string(write.where->first) == "id" ? ids_of(now, std::string(write.into) == "faders") : std::vector<std::string>();
        size_t at = 0;
        for (; at < now.size(); at++) {
            bool fits = true;
            for (const Pair *one = write.where; one && one->first; one++) {
                const JsonValue *field = now[at].find(one->first);
                const std::string name = one->first;
                fits = fits && same(name == "id" ? JsonValue(ids[at]) : field ? *field : name == "step" ? JsonValue(1) : JsonValue(""), told_as(told, one->second));
            }
            if (fits) {
                break;
            }
        }
        Arguments changes;
        if (write.field_named_by) {
            changes.emplace_back(as_text(told_as(told, write.field_named_by)), told_as(told, write.value));
        }
        for (const Pair *one = write.puts; one && one->first; one++) {
            changes.emplace_back(one->first, told_as(told, one->second));
        }
        const JsonValue *bound = raw.find(camel(write.into)), *path = binding(bound);
        // The component shows this change and no other: what else goes by the same place, such as a name with the value in it, it still has to be told
        const auto shows = [&](std::vector<JsonValue> records) {
            JsonValue all = JsonValue::list();
            all.items = std::move(records);
            _shows.options.emplace_back(write.into, std::move(all));
        };
        const JsonValue *whole = path ? nullptr : own_of(doing.surface, doing.one.key, write.into);
        if (whole || (write.without && now.empty())) {          // The component has some that nobody named. All of them are kept with the change, as with that one alone the others would be gone
            JsonValue all = whole ? *whole : read_json(write.without).value;
            const JsonValue id = told_as(told, write.where->second);
            for (JsonValue &one : all.items) {
                for (auto &[field, value] : changes) {
                    if (same(*one.find(write.where->first), id)) {
                        one.at(field) = value;
                    }
                }
            }
            shows(all.items);
            keep(doing, write.into, bound, std::move(all));
        } else if (at < now.size() && at >= places.size() && !path) {      // One that a person added. It is kept with those, and goes to none of the agent's places
            const std::string option = std::string(write.into) + "/+";
            const JsonValue *before = own_of(doing.surface, doing.one.key, option);
            if (JsonValue all = before ? *before : JsonValue::list(); at - places.size() < all.items.size()) {
                std::vector<JsonValue> then = now;
                for (auto &[field, value] : changes) {
                    then[at].at(field) = value;
                    all.items[at - places.size()].at(field) = std::move(value);
                }
                shows(std::move(then));
                keep(doing, option, nullptr, std::move(all));
            }
        } else if (at < now.size()) {
            const int place = place_of(places, at);
            std::vector<JsonValue> then = now;
            for (const auto &[field, value] : changes) {
                then[at].at(field) = value;
            }
            shows(std::move(then));
            for (auto &[field, value] : changes) {
                if (path) {
                    JsonValue to = JsonValue::object();
                    to.add("@path", path->text + "/" + std::to_string(place) + "/" + camel(field));
                    keep(doing, {}, &to, std::move(value));
                } else {
                    const JsonValue *record = bound && place < static_cast<int>(bound->items.size()) ? &bound->items[static_cast<size_t>(place)] : nullptr;
                    keep(doing, std::string(write.into) + "/" + std::to_string(place) + "/" + field, record ? record->find(camel(field)) : nullptr, std::move(value));
                }
            }
        } else if (write.adds != Adds::Nothing) {
            JsonValue more = JsonValue::object();
            for (const Pair *one = write.where; one && one->first; one++) {
                more.add(one->first, told_as(told, one->second));
            }
            if (write.adds == Adds::Off) {
                more.add("on", false);
            }
            for (auto &[field, value] : changes) {
                more.add(field, std::move(value));
            }
            std::vector<JsonValue> then = now;
            then.push_back(more);
            shows(std::move(then));
            Way way;
            if (path && way_to(path->text, doing.one.scope, way)) {
                const JsonValue *all = look_up(doing.surface.data, way);
                JsonValue to = JsonValue::object();
                to.add("@path", path->text + "/" + std::to_string(all ? all->items.size() : 0));
                keep(doing, {}, &to, std::move(more));
            } else if (!path) {
                const std::string option = std::string(write.into) + "/+";
                const JsonValue *before = own_of(doing.surface, doing.one.key, option);
                JsonValue all = before ? *before : JsonValue::list();
                all.items.push_back(std::move(more));
                keep(doing, option, nullptr, std::move(all));
            }
        }
    } else {
        for (const Pair *one = write.puts; one && one->first; one++) {
            _shows.options.emplace_back(one->first, told_as(told, one->second));
        }
        for (const Pair *one = write.puts; one && one->first; one++) {
            keep(doing, one->first, raw.find(camel(one->first)), told_as(told, one->second));
        }
    }
}

void Engine::tell_ours(const Doing &doing, const std::string &call, const JsonValue &args)
{
    const Kind &kind = *doing.said.kind;
    const JsonValue &raw = doing.said.raw;
    const size_t slash = call.find('/');
    const Property *property = option_of(kind, call.substr(0, slash));
    const JsonValue *action = property ? raw.find(property->key) : nullptr;
    const Kind *part = nullptr;
    JsonValue from_data;
    if (property && slash != std::string::npos) {
        const std::string rest = call.substr(slash + 1);
        if (property->type == Type::Options) {              // transport/on_play
            part = property->of;
            property = option_of(*part, rest);
            action = property && action ? action->find(property->key) : nullptr;
        } else {                                            // items/0/on_press: where that one is in what the agent said, as those before it may have been left out
            const size_t next = rest.find('/');
            std::vector<int> places;
            const std::vector<JsonValue> all = now(doing, property->option, places);
            const size_t shown = static_cast<size_t>(atoi(rest.c_str())), at = shown < places.size() ? static_cast<size_t>(places[shown]) : shown;
            const Property *field = property->fields;
            while (field && field->key && (next == std::string::npos || !field->option || rest.substr(next + 1) != field->option)) {
                field++;
            }
            Got got;
            std::string why;
            const bool found = action && find(*action, context(doing.surface, doing.one), got, why) && got.get();
            const JsonValue *record = found && at < got.get()->items.size() ? &got.get()->items[at] : nullptr;
            property = field && field->key ? field : nullptr;
            const JsonValue *one = record && property ? record->find(property->key) : nullptr;
            from_data = one ? *one : JsonValue();
            action = one ? &from_data : nullptr;
        }
    }
    Arguments told;
    for (size_t i = 0; property && property->texts && property->texts[i]; i++) {
        told.emplace_back(property->texts[i], i < args.items.size() ? args.items[i] : JsonValue());
    }
    if (part) {
        for (const Write *write = part->writes; write && write->on && property; write++) {
            for (const Pair *one = write->puts; std::string(write->on) == property->option && one && one->first; one++) {
                const std::string name = call.substr(0, slash);
                const JsonValue *options = raw.find(camel(name));
                _shows.options.emplace_back(name, std::nullopt);
                keep(doing, name + "/" + one->first, options ? options->find(camel(one->first)) : nullptr, told_as(told, one->second));
            }
        }
    }
    bool is_secret = false;                                 // What it is bound to was a secret once, whatever the component is by now
    for (const Write *write = kind.writes; write && write->on; write++) {
        if (call == write->on) {
            for (const Pair *one = write->puts; one && one->first && !write->into; one++) {
                Way way;
                const JsonValue *path = binding(raw.find(camel(one->first)));
                is_secret = is_secret || (path && way_to(path->text, doing.one.scope, way) && doing.surface.secrets.count(path_of(way)));
            }
            this->write(doing, *write, told);
        }
    }
    if (kind.closes && call == kind.closes) {
        doing.surface.closed.insert(doing.one.key);
    }
    if (!action) {
        return;
    }
    const JsonValue *only = kind.keeps_while ? raw.find(camel(kind.keeps_while)) : nullptr;
    const bool keeps = kind.keeps && (!kind.keeps_while || (only && only->is(Is::Bool) && only->on));
    JsonValue more = JsonValue::object();
    for (const auto &[name, value] : told) {
        if (!(keeps && name == kind.keeps) && !is_secret) {
            more.add(camel(name), as_agent(value));
        }
    }
    act(doing, *action, std::move(more));
}

static std::string stamp(int64_t ms)
{
    JsonValue to;
    std::string why;
    Room room;
    Arguments given;
    given.all = {{"value", JsonValue(static_cast<double>(ms))}, {"format", JsonValue("yyyy-MM-dd'T'HH:mm:ss")}};
    const int64_t part = ms % 1000 < 0 ? ms % 1000 + 1000 : ms % 1000;
    return work_out("formatDate", given, room, to, why) ? to.text + "." + digits(part, 3) + "Z" : "1970-01-01T00:00:00.000Z";
}

// What the agent wants to happen then. `more`: what the component tells about it (164)
void Engine::act(const Doing &doing, const JsonValue &action, JsonValue more)
{
    Context context = this->context(doing.surface, doing.one);
    context.by_person = true;
    const JsonValue *event = action.find("event"), *call = action.find("functionCall");
    std::string why;
    Got got;
    const auto fail = [&] { error("EXECUTION_ERROR", doing.surface.id, filled(wrong::BOUND, {{"name", doing.said.id}, {"why", why}})); };
    if (call) {
        if (!find(*call, context, got, why)) {
            fail();
        }
        return;
    }
    if (!event) {
        return;
    }
    Context asked = context;
    asked.sees = Sees::IfAsked;
    const JsonValue *said = event->find("context"), *message = event->find("userMessage"), *name = event->find("name");
    JsonValue written = JsonValue::object();
    if ((said && !deep(*said, asked, written, why)) || (message && !find(*message, context, got, why))) {
        fail();
        return;
    }
    for (auto &[key, value] : written.members) {
        more.at(key) = std::move(value);
    }
    JsonValue all = JsonValue::object(), is = JsonValue::object();
    is.add("name", name ? *name : JsonValue("")).add("surfaceId", doing.surface.id).add("sourceComponentId", doing.said.id);
    if (catalog_named(doing.surface.catalog ? &*doing.surface.catalog : nullptr) != doing.said.catalog) {
        is.add("catalogId", id_of(doing.said.catalog));
    }
    is.add("timestamp", stamp(_app.now ? _app.now() : 0));
    if (message) {
        is.add("userMessage", got.get() ? as_text(*got.get()) : std::string());
    }
    is.add("context", std::move(more));
    send(std::move(all.add("version", "1.0").add("action", std::move(is))), along());
}

// The data goes along with an action and with nothing else (165)
std::string Engine::along()
{
    JsonValue surfaces = JsonValue::object();
    for (const auto &one : _surfaces) {
        if (one->sends_data) {
            Got got;
            std::string why;
            read("/", context(*one, {}), got, why);
            surfaces.add(one->id, got.get() ? *got.get() : JsonValue::object());
        }
    }
    JsonValue all = JsonValue::object();
    return surfaces.members.empty() ? std::string() : compact(all.add("version", "1.0").add("surfaces", std::move(surfaces)));
}

} // namespace arx::a2ui
