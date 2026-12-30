#include "a2ui_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <type_traits>
#include "a2ui_words.hpp"

namespace arx::a2ui {

using Is = JsonValue::Kind;

static const char *const INTEGRITY = "INTEGRITY_ERROR", *const LIMIT = "LIMIT_EXCEEDED", *const DEEP = "RECURSION_LIMIT_EXCEEDED", *const EXPRESSION = "EXPRESSION_ERROR", *const INVALID_CALL = "INVALID_FUNCTION_CALL";
constexpr size_t MOST_PLACES = 64;              // That are remembered as secret, or as typed by a person. With more of them all of the data counts as that, so that nothing gets out by being forgotten

static std::string count_in(const char *words, int count, const char *name = "") { return filled(words, {{"n", std::to_string(count)}, {"name", name}}); }

Engine::Engine(App app) : _app(std::move(app)) {}

std::vector<std::string> Engine::surfaces() const
{
    std::vector<std::string> all;
    for (const auto &one : _surfaces) {
        all.push_back(one->id);
    }
    return all;
}

Engine::Surface *Engine::named(const std::string &id) const
{
    for (const auto &one : _surfaces) {
        if (one->id == id) {
            return one.get();
        }
    }
    return nullptr;
}

Engine::Drawn Engine::drawn(const std::string &surface) const
{
    const Surface *one = named(surface);
    return one ? Drawn{one->made, one->entries, _pictures} : Drawn{};
}

size_t Engine::bytes(const std::string &surface) const
{
    const Surface *one = named(surface);
    if (!one) {
        return 0;
    }
    size_t all = sizeof(Surface) + one->bytes + bytes_of(one->data);
    const std::function<void(const Entries &)> count = [&](const Entries &entries) {
        for (const Entry &each : entries) {
            all += sizeof(Entry) + bytes_of(each.options) + each.teller.key.capacity();
            count(each.children);
            for (const Entry::Page &page : each.pages) {
                all += sizeof(page);
                count(page.children);
            }
        }
    };
    count(*one->entries);
    for (const auto &[key, shown] : one->shown) {
        all += sizeof(Shown) + 2 * key.capacity() + shown.scope.capacity() + 48;
    }
    for (const auto &[key, list] : one->lists) {
        all += sizeof(Numbered) + key.capacity() + list.things.size() * (sizeof(uint64_t) + sizeof(int)) + 48;
    }
    for (const auto &[key, own] : one->own) {
        for (const auto &[option, kept] : own) {
            all += option.capacity() + bytes_of(kept);
        }
    }
    return all;
}

int Engine::listen(std::function<void()> told)
{
    _listeners.emplace_back(++_listener, std::move(told));
    return _listener;
}

void Engine::forget(int listener)
{
    _listeners.erase(std::remove_if(_listeners.begin(), _listeners.end(), [&](const auto &one) { return one.first == listener; }), _listeners.end());
}

void Engine::release()
{
    if (--_held == 0 && _later && !_settling) {
        settled();
    }
}

// Each may take others away
void Engine::tell_all()
{
    const auto all = _listeners;
    for (const auto &[number, told] : all) {
        if (std::any_of(_listeners.begin(), _listeners.end(), [n = number](const auto &one) { return one.first == n; })) {
            told();
        }
    }
}

void Engine::pictures_changed()
{
    _by_person = false;
    _pictures++;
    for (const auto &one : _surfaces) {
        make(*one);
    }
    settled();
}

// --- What the agent says ------------------------------------------------------------------------------------------

void Engine::receive(const std::string &message)
{
    if (_closed) {
        return;
    }
    _by_person = false;
    take(message);
    settled();
}

// Once all is as it is now: to who draws it, and then to the agent
void Engine::settled()
{
    if (_held || _settling) {
        _later = true;
        return;
    }
    _settling = true;
    do {
        _later = false;
        tell_all();
    } while (_later);
    _settling = false;
    if (_sending) {
        return;                                 // The app does something while it is told. What comes of that goes after the rest
    }
    _sending = true;
    for (size_t i = 0; i < _out.size() && !_closed; i++) {
        const auto [message, data] = std::exchange(_out[i], {});
        if (_app.send) {
            _app.send(message, data);
        }
    }
    _out.clear();
    _sending = false;
}

void Engine::send(JsonValue message, std::string data) { _out.emplace_back(compact(message), std::move(data)); }

void Engine::error(const char *code, const std::string &surface, const std::string &message, const std::string *path)
{
    JsonValue all = JsonValue::object(), is = JsonValue::object();
    is.add("code", code).add("surfaceId", surface);
    if (path) {
        is.add("path", *path);
    }
    is.add("message", message);
    send(std::move(all.add("version", "1.0").add("error", std::move(is))));
}

void Engine::refuse(const std::vector<Problem> &problems, const std::string &surface)
{
    int left = _app.limits.errors;
    for (const Problem &one : problems) {
        if (left-- > 0) {
            error(one.code, surface, one.message, &one.path);
        }
    }
}

void Engine::take(const std::string &message)
{
    const Limits &limits = _app.limits;
    if (message.size() > static_cast<size_t>(limits.message_bytes)) {
        error(LIMIT, outline_of(message).surface, "A message can't have more than " + std::to_string(limits.message_bytes) + " bytes.");
        return;
    }
    // Before anything is made of it, as that takes room by what is in there
    const Outline outline = outline_of(message);
    if (outline.depth > static_cast<size_t>(limits.message_depth) || outline.values > static_cast<size_t>(limits.message_values)) {
        const bool deep = outline.depth > static_cast<size_t>(limits.message_depth);
        error(deep ? DEEP : LIMIT, outline.surface, count_in(deep ? wrong::DEEP_MESSAGE : wrong::TOO_LARGE, deep ? limits.message_depth : limits.message_values));
        return;
    }
    JsonRead read = read_json(message, static_cast<size_t>(limits.message_depth) + 1);
    JsonValue &all = read.value;
    Checker checker;
    std::string kind;
    size_t kinds = 0;
    JsonValue *body = nullptr;
    for (auto &[key, one] : all.members) {
        if (key != "version" && kinds++ == 0) {
            kind = key, body = &one;
        }
    }
    const JsonValue *id = body ? body->find("surfaceId") : nullptr, *version = all.find("version");
    const std::string surface_id = id && id->is(Is::Text) ? id->text : std::string();
    const Property *takes = body_of(kind);
    if (!read.error.empty() || !all.is(Is::Object)) {
        checker.add("/", wrong::NOT_AN_OBJECT);
    } else if (!version || !version->is(Is::Text) || version->text != "1.0") {
        checker.add("/version", wrong::VERSION);
    } else if (kinds != 1 || !takes) {
        checker.add("/", wrong::KIND);
    }
    if (!checker.problems.empty()) {
        refuse(checker.problems, surface_id);
        return;
    }
    const bool fine = checker.object(*body, "", takes);
    if (kind == "callRendererFunction" || kind == "agentFunctionResponse") {
        call_from_agent(kind, *body, checker);
        return;
    }
    if (!fine) {
        refuse(checker.problems, surface_id);
        return;
    }
    if (kind == "createSurface") {
        create(*body);
        return;
    }
    Surface *surface = named(surface_id);
    if (kind == "deleteSurface") {
        _surfaces.erase(std::remove_if(_surfaces.begin(), _surfaces.end(), [&](const auto &one) { return one.get() == surface; }), _surfaces.end());
        return;
    }
    if (!surface) {
        error(INTEGRITY, surface_id, filled(wrong::NO_SURFACE, {{"name", surface_id}}));
        return;
    }
    if (kind == "updateComponents") {
        add_components(*surface, body->at("components"));
    } else {
        const JsonValue *path = body->find("path");
        put_data(*surface, path ? path->text : std::string(), {}, std::move(body->at("value")));
    }
    make(*surface);
}

// No function of the two catalogs can be called by an agent, and none of an agent is called from here (170)
void Engine::call_from_agent(const std::string &kind, const JsonValue &body, const Checker &checker)
{
    const JsonValue *id = body.find("functionCallId"), *call = body.find("callFunction");
    if (!id || !id->is(Is::Text)) {
        refuse(checker.problems, "");
        return;
    }
    const auto error = [&](const std::string &message) {
        JsonValue all = JsonValue::object(), is = JsonValue::object();
        is.add("code", INVALID_CALL).add("functionCallId", *id).add("message", message);
        send(std::move(all.add("version", "1.0").add("error", std::move(is))));
    };
    if (kind == "agentFunctionResponse") {
        error(filled(wrong::NO_CALL, {{"name", id->text}}));
        return;
    }
    const JsonValue *name = call ? call->find("@call") : nullptr, *from = call ? call->find("catalogId") : nullptr;
    if (!checker.problems.empty() || !name || !name->is(Is::Text) || !from || !from->is(Is::Text)) {
        error(!checker.problems.empty() ? checker.problems[0].message : filled(wrong::MISSING, {{"name", name && name->is(Is::Text) ? "catalogId" : "@call"}}));
        return;
    }
    const Catalog catalog = catalog_named(&from->text);
    const bool known = name->text == "@index" || (catalog == Catalog::Basic && function_named(name->text));
    JsonValue all = JsonValue::object(), response = JsonValue::object(), why = JsonValue::object();
    why.add("code", INVALID_CALL).add("message", catalog == Catalog::Unknown ? filled(wrong::NO_CATALOG, {{"name", from->text}}) : filled(known ? wrong::AGENT_CALL : wrong::NO_FUNCTION, {{"name", name->text}}));
    response.add("functionCallId", *id).add("error", std::move(why));
    send(std::move(all.add("version", "1.0").add("rendererFunctionResponse", std::move(response))));
}

void Engine::create(JsonValue &body)
{
    const std::string id = body.at("surfaceId").text;
    const JsonValue *catalog = body.find("catalogId"), *sends = body.find("sendDataModel");
    static const std::string CATALOG = "/catalogId";
    if (named(id)) {
        error(INTEGRITY, id, filled(wrong::SURFACE_THERE, {{"name", id}}));
    } else if (catalog && catalog_named(&catalog->text) == Catalog::Unknown) {
        error("CATALOG_NOT_FOUND", id, filled(wrong::NO_CATALOG, {{"name", catalog->text}}), &CATALOG);
    } else if (static_cast<int>(_surfaces.size()) >= _app.limits.surfaces) {
        error(LIMIT, id, count_in(wrong::TOO_MANY_SURFACES, _app.limits.surfaces));
    } else {
        _surfaces.push_back(std::make_unique<Surface>());
        Surface &surface = *_surfaces.back();
        surface.id = id;
        surface.made = ++_made;
        surface.catalog = catalog ? std::optional<std::string>(catalog->text) : std::nullopt;
        surface.sends_data = sends && sends->on;
        if (JsonValue *data = body.find("dataModel")) {
            put_data(surface, {}, {}, std::move(*data));
        }
        if (JsonValue *components = body.find("components")) {
            add_components(surface, *components);
        }
        make(surface);
    }
}

// What a component is made of, and where it says so. `each` gives true to go on
template <class Each> static bool each_child(const JsonValue &raw, const Property *properties, const std::string &path, const Each &each)
{
    for (const Property *one = properties; one && one->key; one++) {
        const JsonValue *value = raw.find(one->key);
        const std::string at = path + "/" + one->key;
        if (!value) {
            continue;
        }
        if (one->type == Type::Child ? !each(value->text, at) : one->type == Type::Children && value->is(Is::Object) && !each(value->find("componentId")->text, at + "/componentId")) {
            return false;
        }
        for (size_t i = 0; i < value->items.size() && (one->type == Type::Children || one->type == Type::PlainRecords); i++) {
            const std::string next = at + "/" + std::to_string(i);
            if (one->type == Type::Children ? !each(value->items[i].text, next) : !each_child(value->items[i], one->fields, next, each)) {
                return false;
            }
        }
    }
    return true;
}

static bool is_page(const Kind *kind) { return kind->component && std::string(kind->component) == "page"; }

// Each by itself, in order. One that won't do is as if it hadn't been sent, and the others are taken (166)
void Engine::add_components(Surface &surface, JsonValue &all)
{
    std::vector<Problem> problems;
    bool full = false;
    for (size_t i = 0; i < all.items.size(); i++) {
        const std::string path = "/components/" + std::to_string(i);
        Checker checker(surface.catalog ? &*surface.catalog : nullptr);
        std::optional<Said> said = read_component(surface, all.items[i], path, checker);
        if (said) {
            const auto before = surface.components.find(said->id);
            const bool there = before != surface.components.end();
            const size_t bytes = surface.bytes - (there ? before->second.bytes : 0) + said->bytes;
            const bool room = bytes + bytes_of(surface.data) <= static_cast<size_t>(_app.limits.surface_bytes), few = there || static_cast<int>(surface.components.size()) < _app.limits.components;
            if (!room || !few) {
                if (!std::exchange(full, true)) {
                    checker.problems.push_back({LIMIT, path, few ? "A surface can't take more than " + std::to_string(_app.limits.surface_bytes) + " bytes." : count_in(wrong::TOO_MANY_COMPONENTS, _app.limits.components)});
                }
            } else {
                // What the agent says goes before what a person changed and it has no place for, and what was closed opens again
                const std::string id = said->id;
                const auto is_its = [&](const std::string &key) { return is_in(key, id); };
                for (auto one = surface.own.begin(); one != surface.own.end();) {
                    one = is_its(one->first) ? surface.own.erase(one) : std::next(one);
                }
                for (auto one = surface.closed.begin(); one != surface.closed.end();) {
                    one = is_its(*one) ? surface.closed.erase(one) : std::next(one);
                }
                said->said = ++_said;
                surface.bytes = bytes;
                surface.components[id] = std::move(*said);
            }
        }
        problems.insert(problems.end(), checker.problems.begin(), checker.problems.end());
    }
    refuse(problems, surface.id);
}

std::optional<Engine::Said> Engine::read_component(const Surface &surface, JsonValue &raw, const std::string &path, Checker &checker) const
{
    if (!raw.is(Is::Object)) {
        checker.bad(path, what::OBJECT);
        return {};
    }
    const JsonValue *name = raw.find("component"), *own = raw.find("@catalogId"), *id = raw.find("id");
    if (!name || !name->is(Is::Text) || (own && !own->is(Is::Text))) {
        for (const auto &[key, one] : {std::pair("component", name), std::pair("@catalogId", own)}) {
            if (one ? !one->is(Is::Text) : key == std::string("component")) {
                checker.bad(path + "/" + key, what::STRING);
            }
        }
        return {};
    }
    if (!id || !is_id(*id)) {
        checker.bad(path + "/id", what::ID);
    }
    const std::string *from = own ? &own->text : surface.catalog ? &*surface.catalog : nullptr;
    const Catalog catalog = catalog_named(from);
    if (catalog == Catalog::None || catalog == Catalog::Unknown) {
        checker.add(path + (own ? "/@catalogId" : "/component"), from ? filled(wrong::NO_CATALOG, {{"name", *from}}) : wrong::NO_DEFAULT_CATALOG, "CATALOG_NOT_FOUND");
        return {};
    }
    Said said;
    said.catalog = catalog;
    said.kind = kind_of(catalog == Catalog::Ours ? KINDS : BASIC, name->text);
    if (!said.kind) {
        checker.add(path + "/component", filled(wrong::NO_COMPONENT, {{"name", name->text}}));
        return {};
    }
    checker.object(raw, path, ENVELOPE, said.kind);
    if (!checker.problems.empty()) {
        return {};
    }
    said.id = id->text;
    const auto is_shown_as_page = [&](const std::string &child) {
        const auto one = surface.components.find(child);
        return one != surface.components.end() && is_page(one->second.kind);
    };
    each_child(raw, said.kind->properties, path, [&](const std::string &child, const std::string &at) {
        if (leads_to(surface, child, said.id)) {
            checker.add(at, filled(wrong::CIRCLE, {{"name", said.id}}));
        } else if (is_shown_as_page(child)) {
            checker.add(at, wrong::PARENT, "UNALLOWED_PARENT");
        }
        return true;
    });
    if (is_page(said.kind) && said.id != "root") {
        for (const auto &[other, one] : surface.components) {
            if (other != said.id && !each_child(one.raw, one.kind->properties, {}, [&](const std::string &child, const std::string &) { return child != said.id; })) {
                checker.add(path + "/component", wrong::PARENT, "UNALLOWED_PARENT");
                break;
            }
        }
    }
    if (!checker.problems.empty()) {
        return {};
    }
    for (const char *known : {"id", "component", "@catalogId", "@metadata"}) {     // They are kept elsewhere, or mean nothing here
        erase(raw, known);
    }
    said.raw = std::move(raw);
    said.bytes = sizeof(Said) + bytes_of(said.raw);
    return said;
}

bool Engine::leads_to(const Surface &surface, const std::string &from, const std::string &to) const
{
    std::vector<std::string> open = {from};
    std::set<std::string> seen;
    while (!open.empty()) {
        const std::string id = std::move(open.back());
        open.pop_back();
        if (id == to) {
            return true;
        }
        const auto said = surface.components.find(id);
        if (seen.insert(id).second && said != surface.components.end()) {
            each_child(said->second.raw, said->second.kind->properties, {}, [&](const std::string &child, const std::string &) { return open.push_back(child), true; });
        }
    }
    return false;
}

void Engine::remember(std::set<std::string> &places, const std::string &place)
{
    places.insert(place);
    if (places.size() > MOST_PLACES) {
        places = {""};
    }
}

// Puts something into the data, and tells the agent if that can't be
bool Engine::put_data(Surface &surface, const std::string &path, const std::string &scope, JsonValue value)
{
    const auto no_place = [&](const std::string &name) {
        error("DATA_ERROR", surface.id, filled(wrong::PATH, {{"name", name}}));
        return false;
    };
    const Limits &limits = _app.limits;
    Way way;
    if (!way_to(path, scope, way)) {
        return no_place(path);
    }
    if (!can_put(surface.data, way, limits.index)) {
        return no_place(path_of(way));
    }
    if (!value.is(Is::Null)) {
        // What it would be, before anything changes
        Outline is, was, gone;
        measure(surface.data, 0, was);
        measure(value, way.size(), is);
        const JsonValue *before = look_up(surface.data, way);
        if (before) {
            measure(*before, 0, gone);
        }
        const size_t more = made_by(surface.data, way);
        const bool deep = is.depth > static_cast<size_t>(limits.message_depth);
        if (deep || was.values - gone.values + is.values + more > static_cast<size_t>(limits.values)) {
            error(LIMIT, surface.id, count_in(deep ? wrong::DEEP_MESSAGE : wrong::TOO_MANY_VALUES, deep ? limits.message_depth : limits.values));
            return false;
        }
        if (surface.bytes + bytes_of(surface.data) + bytes_of(value) + more * sizeof(JsonValue) > static_cast<size_t>(limits.surface_bytes) + (before ? bytes_of(*before) : 0)) {
            error(LIMIT, surface.id, "A surface can't take more than " + std::to_string(limits.surface_bytes) + " bytes.");
            return false;
        }
    }
    put(surface.data, way, std::move(value));
    const std::string place = path_of(way);
    if (_by_person) {
        remember(surface.typed, place);
    } else {
        for (auto one = surface.typed.begin(); one != surface.typed.end();) {
            one = is_in(*one, place) ? surface.typed.erase(one) : std::next(one);
        }
    }
    return true;
}

// --- Values -------------------------------------------------------------------------------------------------------

Engine::Context Engine::context(Surface &surface, const Place &place, Sees sees) const
{
    return {surface, place, catalog_named(surface.catalog ? &*surface.catalog : nullptr), sees};       // A call that doesn't say its catalog is from that of the surface, and never from that of the component around it
}

bool Engine::read(const std::string &path, const Context &context, Got &to, std::string &why)
{
    Way way;
    if (!way_to(path, context.place.scope, way)) {
        why = filled(wrong::PATH, {{"name", path}});
        return false;
    }
    Surface &surface = context.surface;
    const std::string place = path_of(way);
    const auto touches = [&](const std::string &one) { return is_in(one, place) || is_in(place, one); };
    _touched = _touched || std::any_of(surface.typed.begin(), surface.typed.end(), touches) || std::any_of(surface.secrets.begin(), surface.secrets.end(), touches);
    if (context.instead && *context.instead == place) {
        to.is(context.instead_value);
        return true;
    }
    const JsonValue *found = look_up(surface.data, way);
    to.is(found);
    if (context.sees == Sees::All || !found) {
        return true;
    }
    for (const std::string &secret : surface.secrets) {
        if (secret == place && context.sees == Sees::IfAsked) {
            to.is(found);
            return true;
        }
        if (is_in(place, secret)) {
            to.is(nullptr);                     // It is that, or in it
            return true;
        }
        if (is_in(secret, place)) {             // An object around it, without it
            Way inside;
            JsonValue without = *to.get();
            if (way_to(secret.substr(place.size()), {}, inside)) {
                put(without, inside, JsonValue());
            }
            to.is(std::move(without));
        }
    }
    return true;
}

static const JsonValue *binding(const JsonValue *raw)
{
    const JsonValue *path = raw ? raw->find("@path") : nullptr;
    return path && path->is(Is::Text) ? path : nullptr;
}
static const JsonValue *call_of(const JsonValue *raw)
{
    const JsonValue *name = raw ? raw->find("@call") : nullptr;
    return name && name->is(Is::Text) ? name : nullptr;
}

namespace {
// What a call is given: as JSON in a component, or in a template
struct Written {
    const JsonValue *all;
    size_t size() const { return all ? all->members.size() : 0; }
    const std::string &name(size_t i) const { return all->members[i].first; }
    const JsonValue &operator[](size_t i) const { return all->members[i].second; }
    static const std::string *plain(const JsonValue &one)       // A template that is written here
    {
        const JsonValue *inside = one.is(Is::Object) && one.members.size() == 1 ? one.find("value") : nullptr;
        return one.is(Is::Text) ? &one.text : inside && inside->is(Is::Text) ? &inside->text : nullptr;
    }
    static bool is_list(const JsonValue &one) { return one.is(Is::List); }
};
struct InTemplate {
    const Expression &call;
    size_t size() const { return call.args.size(); }
    const std::string &name(size_t i) const { return call.args[i].first; }
    const Expression &operator[](size_t i) const { return call.args[i].second; }
    static const std::string *plain(const Expression &one) { return one.is == Expression::Said && one.value.is(Is::Text) ? &one.value.text : nullptr; }
    static bool is_list(const Expression &) { return false; }
};
}

// What a value, a path or a call comes to
bool Engine::find(const JsonValue &raw, const Context &context, Got &to, std::string &why, int depth)
{
    if (const JsonValue *path = binding(&raw)) {
        return read(path->text, context, to, why);
    }
    if (const JsonValue *name = call_of(&raw)) {
        Context inside = context;
        const JsonValue *own = raw.find("catalogId");
        const Catalog catalog = own && own->is(Is::Text) ? catalog_named(&own->text) : Catalog::None;
        inside.catalog = catalog == Catalog::Ours || catalog == Catalog::Basic ? catalog : context.catalog;
        return work(name->text, Written{raw.find("args")}, inside, to, why, depth);
    }
    to.is(&raw);
    return true;
}

bool Engine::express(const Expression &one, const Context &context, Got &to, std::string &why, int depth)
{
    if (one.is == Expression::Path) {
        return read(one.name, context, to, why);
    }
    if (one.is == Expression::Call) {
        return work(one.name, InTemplate{one}, context, to, why, depth);
    }
    to.is(&one.value);
    return true;
}

// Only what the agent wrote in the component is read as a template. What comes out of the data is words, whoever wrote those (169)
bool Engine::fill(const std::string &text, const Context &context, Got &to, std::string &why, int depth)
{
    std::vector<Expression> parts;
    if (!read_template(text, _app.limits.depth, parts)) {
        why = filled(wrong::EXPRESSION, {{"name", text}});
        return false;
    }
    std::string all;
    const size_t most = 4 * static_cast<size_t>(_app.limits.text) + 4;      // Longer than any text that is shown
    for (const Expression &one : parts) {
        Got got;
        if (!express(one, context, got, why, depth + 1)) {
            return false;
        }
        all += got.get() && all.size() < most ? as_text(*got.get()) : std::string();
    }
    to.is(JsonValue(all.size() > most ? first_letters(all, _app.limits.text + 1) : std::move(all)));
    return true;
}

template <class Args> bool Engine::work(const std::string &name, const Args &args, const Context &context, Got &to, std::string &why, int depth)
{
    if (depth > _app.limits.depth) {
        why = count_in(wrong::DEEP_MESSAGE, _app.limits.depth);
        return false;
    }
    Context inside = context;
    inside.sees = context.sees == Sees::All ? Sees::All : Sees::Nothing;        // A secret that is asked for is that value itself, and nothing that is made of it (168)
    const auto one = [&](const auto &raw, Got &got) {
        if constexpr (std::is_same_v<std::decay_t<decltype(raw)>, JsonValue>) {
            return find(raw, inside, got, why, depth + 1);
        } else {
            return express(raw, inside, got, why, depth + 1);
        }
    };
    if (name == "@index") {
        if (context.place.index < 0) {
            why = wrong::INDEX;
            return false;
        }
        double offset = 0;
        for (size_t i = 0; i < args.size(); i++) {
            Got got;
            if (args.name(i) == "offset") {
                if (!one(args[i], got)) {
                    return false;
                }
                offset = got.get() ? as_number(*got.get()).value_or(0) : 0;
            }
        }
        to.is(JsonValue(context.place.index + offset));
        return true;
    }
    const Function *function = context.catalog == Catalog::Basic ? function_named(name) : nullptr;
    if (!function) {
        why = filled(wrong::NO_FUNCTION, {{"name", name}});
        return false;
    }
    for (const Property *takes = function->takes; takes->key; takes++) {
        bool there = !takes->is(REQUIRED);
        for (size_t i = 0; i < args.size() && !there; i++) {
            there = args.name(i) == takes->key;
        }
        if (!there) {
            why = filled(wrong::MISSING, {{"name", name + "." + takes->key}});
            return false;
        }
    }
    a2ui::Arguments given;
    for (size_t i = 0; i < args.size(); i++) {
        if (name == "formatString") {
            if (args.name(i) != "value") {
                continue;
            }
            if (const std::string *text = Args::plain(args[i])) {
                return fill(*text, inside, to, why, depth);
            }
        }
        Got got;
        JsonValue all = JsonValue::list();
        if (args.name(i) == "values" && Args::is_list(args[i])) {
            if constexpr (std::is_same_v<Args, Written>) {
                for (const JsonValue &each : args[i].items) {
                    Got value;
                    if (!one(each, value)) {
                        return false;
                    }
                    all.items.push_back(value.get() ? *value.get() : JsonValue());
                }
            }
            got.is(std::move(all));
        } else if (!one(args[i], got)) {
            return false;
        }
        if (name == "formatString") {
            to.is(JsonValue(got.get() ? as_text(*got.get()) : std::string()));
            return true;
        }
        given.all.emplace_back(args.name(i), got.get() ? *got.get() : JsonValue());
    }
    if (name == "openUrl") {
        if (!context.by_person) {
            why = filled(wrong::BY_A_PERSON, {{"name", name}});
            return false;
        }
        const std::string address = as_text(given["url"]);
        std::string start = address.substr(0, 8);
        for (char &letter : start) {
            letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + 32) : letter;
        }
        if (!_app.open_url || !(begins_with(start, "http://") || begins_with(start, "https://"))) {
            why = wrong::URL;
            return false;
        }
        _app.open_url(address);
        to.is(JsonValue());
        return true;
    }
    JsonValue result;
    if (!work_out(name, given, _touched ? _typed_room : _room, result, why)) {
        return false;
    }
    to.is(std::move(result));
    return true;
}

// For what an event tells: also what is further in. Names that begin with @@ have one of them
bool Engine::deep(const JsonValue &raw, const Context &context, JsonValue &to, std::string &why)
{
    if (binding(&raw) || call_of(&raw)) {
        Got got;
        if (!find(raw, context, got, why)) {
            return false;
        }
        to = got.get() ? *got.get() : JsonValue();
        return true;
    }
    if (raw.items.empty() && raw.members.empty()) {
        to = raw;
        return true;
    }
    to = raw.is(Is::List) ? JsonValue::list() : JsonValue::object();
    for (const JsonValue &one : raw.items) {
        to.items.emplace_back();
        if (!deep(one, context, to.items.back(), why)) {
            return false;
        }
    }
    for (const auto &[key, one] : raw.members) {
        if (!deep(one, context, to.at(begins_with(key, "@@") ? key.substr(1) : key), why)) {
            return false;
        }
    }
    return true;
}

// --- What is shown ------------------------------------------------------------------------------------------------

static std::string joined(const std::string &a, const char *between, const std::string &b) { return b.empty() ? a : a + between + b; }

static uint64_t hash_of_name(const std::string &name) { return hash_of(JsonValue(name)); }

void Engine::went_by(Making &making, const std::string &name)
{
    if (_touched || _hushed) {
        making.typed.insert(hash_of_name(name));
    }
}

void Engine::note(Making &making, const char *code, const std::string &name, std::string message)
{
    went_by(making, name);
    if (_touched || _hushed) {
        return;
    }
    const uint64_t what = hash_of(JsonValue(code + message));
    if (std::none_of(making.told.begin(), making.told.end(), [&](const Told &one) { return one.what == what; }) && making.told.size() < static_cast<size_t>(10 * _app.limits.errors)) {
        making.told.push_back({hash_of_name(name), what, code, std::move(message)});
    }
}

void Engine::wrong_bound(Making &making, const std::string &name, const char *what, const Values &with) { note(making, EXPRESSION, name, filled(wrong::BOUND_WRONG, {{"name", name}, {"what", filled(what, with)}})); }

// Each drawing of a surface has all of it, and so has what a person does before that. With one sum for both a page would show something else after a press than after a message, though nothing in it is another
void Engine::fill_room() { _room = _typed_room = {_app.limits.pattern, _app.limits.matched, _app.limits.patterns_work}; }

void Engine::make(Surface &surface)
{
    _verdicts.clear();
    Making making{surface};
    Entries all;
    // A place that becomes a secret only now may have been shown by what comes before that field. Then all of it is made once more: at most twice, as the same fields have the same places
    for (std::set<std::string> secrets = {"none"}; secrets != surface.secrets;) {
        secrets = surface.secrets;
        fill_room();                            // What was made before that doesn't count
        making.shown.clear(), making.lists.clear(), making.over.clear(), making.told.clear(), making.typed.clear(), all.clear();
        _hushed = false;
        build("root", {}, 1, making, all);
    }
    if (!all.empty()) {
        const Kind *kind = component_named(all[0].component);
        if (all.size() > 1 || !kind || !kind->is(FILLS)) {      // A page is put around what doesn't fill the screen (159)
            if (all.size() == 1 && all[0].component == "in_a_column") {
                Entries inside = std::move(all[0].children);
                all = std::move(inside);
            }
            Entry page;
            page.component = "page";
            page.teller = {surface.made, "page", 0, {}};
            page.has_children = true;
            page.children = std::move(all);
            all.clear();
            all.push_back(std::move(page));
        }
    }
    for (Entry &one : making.over) {
        all.push_back(std::move(one));
    }
    point(all, making);
    surface.entries = std::make_shared<Entries>(std::move(all));
    surface.shown = std::move(making.shown);
    if (surface.lists.size() > static_cast<size_t>(_app.limits.drawn)) {        // An agent that makes ever new lists in lists. No number is given again all the same
        for (const auto &one : surface.lists) {
            surface.last = std::max(surface.last, one.second.last);
        }
        surface.lists.clear();
    }
    for (auto &[list, one] : making.lists) {
        surface.lists[list] = std::move(one);           // One that isn't shown just now keeps its numbers
    }
    for (auto one = surface.own.begin(); one != surface.own.end();) {
        const bool gone = one->first.find('/') != std::string::npos && !surface.shown.count(one->first);
        one = gone ? surface.own.erase(one) : std::next(one);       // What was made from a list and is gone is another one if it comes again
    }
    // Each once, for as long as it is so
    int left = _app.limits.errors;
    std::map<uint64_t, uint64_t> told;
    for (const Told &one : making.told) {
        told[one.what] = one.name;
        if (!surface.told.count(one.what) && left-- > 0) {
            error(one.code, surface.id, one.message);
        }
    }
    for (const auto &[what, name] : surface.told) {
        if (making.typed.count(name)) {
            told.emplace(what, name);           // Whether it is right now goes by what a person typed. To be told again after that would say so
        }
    }
    surface.told = std::move(told);
}

void Engine::build(const std::string &id, const Place &place, int depth, Making &making, Entries &to)
{
    Surface &surface = making.surface;
    _touched = false;
    const auto found = surface.components.find(id);
    if (found == surface.components.end()) {
        return;                                 // It may still come (158)
    }
    const Said &said = found->second;
    const std::string key = joined(id, "/", place.ending);
    if (depth > _app.limits.depth) {
        note(making, DEEP, id, count_in(wrong::TOO_DEEP, _app.limits.depth, id.c_str()));
        return;
    }
    if (making.shown.count(key)) {
        note(making, INTEGRITY, id, filled(wrong::TWICE, {{"name", id}}));
        return;
    }
    if (static_cast<int>(making.shown.size()) >= _app.limits.drawn) {
        note(making, LIMIT, {}, count_in(wrong::TOO_MANY_DRAWN, _app.limits.drawn));
        return;
    }
    Shown &one = making.shown[key];             // It stays where it is while others are added
    static_cast<Place &>(one) = place;
    one.key = key, one.id = id, one.said = said.said;
    if (surface.closed.count(key)) {
        return;
    }
    Entries made;
    said.catalog == Catalog::Ours ? build_ours(said, one, depth, making, made) : build_basic(said, one, depth, making, made);
    for (Entry &each : made) {
        const Kind *kind = component_named(each.component);
        (kind && kind->is(OVER) ? making.over : to).push_back(std::move(each));
    }
}

// What the things of a list are known by: their own `id`, if all have one and no two the same (163)
static bool own_ids(const std::vector<JsonValue> &all, size_t count, std::vector<std::string> &ids)
{
    for (size_t i = 0; i < count; i++) {
        const JsonValue *id = all[i].find("id");
        const std::string text = id && (id->is(Is::Text) || id->is(Is::Number)) ? as_text(*id) : std::string();
        if (text.empty() || text.size() > 48 || !std::all_of(text.begin(), text.end(), [](char one) { return (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || (one >= '0' && one <= '9') || one == '_' || one == '-'; })) {
            return false;
        }
        ids.push_back(text);
    }
    std::vector<std::string> sorted = ids;
    std::sort(sorted.begin(), sorted.end());
    return std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end();
}

// Numbers for things without ids of their own. One that is the same in everything as one before is that one, wherever it is by now, and of the rest the first is the first that is left. A number that is gone isn't given again
std::vector<std::string> Engine::numbered(const std::string &list, const std::vector<JsonValue> &all, size_t count, Making &making)
{
    const auto found = making.surface.lists.find(list);
    Numbered was = found == making.surface.lists.end() ? Numbered{{}, {}, making.surface.last} : found->second, now;
    std::vector<bool> taken(was.numbers.size());
    now.last = was.last;
    now.numbers.assign(count, 0);
    // A list that didn't change, or only grew at its end, needs no search
    std::map<uint64_t, std::vector<size_t>> left;
    for (size_t i = was.things.size(); i-- > 0;) {
        left[was.things[i]].push_back(i);
    }
    for (size_t i = 0; i < count; i++) {
        now.things.push_back(hash_of(all[i]));
        const auto same = left.find(now.things.back());
        if (same != left.end() && !same->second.empty()) {
            now.numbers[i] = was.numbers[same->second.back()];
            taken[same->second.back()] = true;
            same->second.pop_back();
        }
    }
    size_t next = 0;
    std::vector<std::string> ids;
    for (int &number : now.numbers) {
        if (!number) {
            while (next < taken.size() && taken[next]) {
                next++;
            }
            number = next < taken.size() ? was.numbers[next++] : ++now.last;
        }
        ids.push_back(std::to_string(number));
    }
    making.lists[list] = std::move(now);
    return ids;
}

// The things of a list that something is made for. `at`: where they are
std::vector<std::string> Engine::things_of(const JsonValue &raw, const Place &place, Making &making, const std::string &name, std::string &at)
{
    const std::string &path = raw.find("path")->text;
    _touched = false;
    Got got;
    std::string why;
    if (!read(path, context(making.surface, place), got, why)) {
        note(making, EXPRESSION, name, filled(wrong::BOUND, {{"name", name}, {"why", why}}));
        return {};
    }
    went_by(making, name);
    if (!got.get() || got.get()->is(Is::Null)) {
        return {};
    }
    if (!got.get()->is(Is::List)) {
        wrong_bound(making, name, what::LIST);
        return {};
    }
    Way way;
    way_to(path, place.scope, way);
    at = path_of(way);
    _touched = false;                           // What is made of each thing is another matter
    const std::vector<JsonValue> &all = got.get()->items;
    const size_t count = std::min(all.size(), static_cast<size_t>(_app.limits.drawn));      // More are never shown
    std::vector<std::string> ids;
    if (!own_ids(all, count, ids)) {
        ids = numbered(name + "/" + place.ending, all, count, making);
    }
    return ids;
}

// What is in something: those that are named, or one for each thing in a list
void Engine::inside(const JsonValue *raw, const Place &place, int depth, Making &making, const std::string &name, Entries &to)
{
    if (!raw || !raw->is(Is::Object)) {
        for (size_t i = 0; raw && i < raw->items.size(); i++) {
            build(raw->items[i].text, place, depth + 1, making, to);
        }
        return;
    }
    const std::string &component = raw->find("componentId")->text;
    Place inside;
    std::string at;
    const std::vector<std::string> ids = things_of(*raw, place, making, name, at);
    for (size_t i = 0; i < ids.size(); i++) {
        inside.scope = at + "/" + std::to_string(i), inside.ending = place.ending.empty() ? ids[i] : place.ending + "-" + ids[i], inside.index = static_cast<int>(i);
        build(component, inside, depth + 1, making, to);
    }
}

const JsonValue *Engine::own_of(const Surface &surface, const std::string &key, const std::string &option) const
{
    const auto own = surface.own.find(key);
    if (own != surface.own.end()) {
        for (const auto &[name, value] : own->second) {
            if (name == option) {
                return &value;
            }
        }
    }
    return nullptr;
}

// A list with what a person changed in it. `own` has option/2/field for one record, by its place in what the agent wrote and not in what is shown: one before it that was left out can still come. And option/+ for those that are more, which
// have none of the agent's places
void with_own(std::optional<JsonValue> &value, const std::string &option, const std::vector<std::pair<std::string, JsonValue>> &own, const std::vector<int> &places)
{
    for (const auto &[key, each] : own) {
        if (value && begins_with(key, option + "/") && key != option + "/+") {
            const size_t end = key.find('/', option.size() + 1);
            const auto at = std::find(places.begin(), places.end(), atoi(key.c_str() + option.size() + 1));
            if (end != std::string::npos && at != places.end() && at - places.begin() < static_cast<std::ptrdiff_t>(value->items.size())) {
                value->items[static_cast<size_t>(at - places.begin())].at(key.substr(end + 1)) = each;
            }
        }
    }
    for (const auto &[key, each] : own) {
        if (key == option + "/+") {
            if (!value) {
                value = JsonValue::list();
            }
            value->items.insert(value->items.end(), each.items.begin(), each.items.end());
        }
    }
}

template <class Each> static void each_option_of(const Write &write, const Each &each)
{
    for (const Pair *one = write.puts; one && one->first && !write.into; one++) {
        each(one->first);
    }
    for (const char *one : {write.into, write.toggles, write.orders}) {
        if (one) {
            each(one);
        }
    }
}

Entry Engine::entry(const char *component, const Said &said, const Shown &one, const char *part) const
{
    Entry made;
    made.component = component;
    made.teller = {0, joined(one.key, "#", part), said.said, {}};
    const Kind *kind = component_named(component);
    if (kind && kind->is(HAS_ID)) {
        made.options.add("id", joined(joined(said.id, "-", one.ending), "-", part));
    }
    return made;
}

// What an agent calls it for who doesn't see it
std::string Engine::called(const Said &said, const Shown &one, Making &making)
{
    const JsonValue *all = said.raw.find("@accessibility");
    return all ? text(all->find("label"), said.id + ".@accessibility.label", one, making).value_or(std::string()) : std::string();
}

std::optional<std::string> Engine::text(const JsonValue *raw, const std::string &name, const Shown &one, Making &making)
{
    static const Property TEXT = {"", nullptr, Type::String};
    std::optional<JsonValue> found = value(raw, TEXT, name, "", one, making);
    return found ? std::optional<std::string>(std::move(found->text)) : std::nullopt;
}

// The options of one of the kit's own components. False: it waits for one that it has to have
bool Engine::options_of(const Said &said, const Shown &one, Making &making, Entry &made)
{
    Surface &surface = making.surface;
    const Kind &kind = *said.kind;
    const auto own = surface.own.find(one.key);
    static const Own NONE;
    const Own &changed = own == surface.own.end() ? NONE : own->second;
    made = entry(kind.component, said, one);
    made.called = called(said, one, making);
    bool waits = false;
    const size_t told = making.told.size();
    each_property(kind, [&](const Property &property) {
        if (!property.option) {
            return true;                        // What is in it, and checks: below
        }
        const std::string option = property.option, name = said.id + "." + property.key;
        const JsonValue *raw = said.raw.find(property.key);
        if (property.type == Type::Action) {
            if (raw && !(kind.nobody_did && option == kind.nobody_did)) {       // Nobody's action isn't one (164)
                made.options.add(option, true);
            }
            return true;
        }
        const bool secret = kind.secret && option == kind.secret;
        if (const JsonValue *path = secret ? binding(raw) : nullptr) {
            Way way;
            if (way_to(path->text, one.scope, way)) {
                remember(surface.secrets, path_of(way));
            } else {
                note(making, EXPRESSION, name, filled(wrong::BOUND, {{"name", name}, {"why", filled(wrong::PATH, {{"name", path->text}})}}));
            }
        }
        const JsonValue *kept = own_of(surface, one.key, option);
        _touched = false;                       // What a person changed is there in any case, whatever the option before this one went by
        std::vector<int> places;
        std::optional<JsonValue> value = kept ? std::optional<JsonValue>(*kept) : this->value(raw, property, name, option, one, making, false, secret ? Sees::All : Sees::Nothing, &places);
        if (property.is(REQUIRED) && _touched && !_hushed) {    // Whether it is there at all goes by that, so nothing is told of it
            for (_hushed = true; making.told.size() > told; making.told.pop_back()) {
                making.typed.insert(making.told.back().name);
            }
        }
        if (!kept && property.type == Type::Records) {
            with_own(value, option, changed, places);
        }
        if (value) {
            made.options.add(option, std::move(*value));
        } else if (property.is(REQUIRED)) {
            waits = true;                       // It comes once what it is bound to is there
            return false;
        } else if (property.is(NULLABLE) && raw) {
            made.options.add(option, JsonValue());      // Nobody knows it, which isn't the same as not having said it (161)
        }
        return true;
    });
    if (waits) {
        return false;
    }
    // What a person changes is told in any case, as somebody has to keep it (160)
    for (const Write *write = kind.writes; write && write->on; write++) {
        bool is_said = false;
        each_option_of(*write, [&](const char *option) { is_said = is_said || said.raw.find(camel(option)); });
        if ((is_said || !write->only_if_said) && option_of(kind, write->on)) {
            made.options.add(write->on, true);
        }
    }
    if (kind.closes) {
        made.options.add(kind.closes, true);
    }
    return true;
}

std::string Engine::page_label(const JsonValue &page, size_t at, const Said &said, const Shown &one, Making &making) { return text(page.find("label"), said.id + ".pages." + std::to_string(at) + ".label", one, making).value_or(std::string()); }

// One of the kit's own components. What is in it is made from in here, so this has little of its own on the stack
void Engine::build_ours(const Said &said, const Shown &one, int depth, Making &making, Entries &to)
{
    const Kind &kind = *said.kind;
    const bool hushed = _hushed;
    to.emplace_back();
    Entry &made = to.back();
    if (!options_of(said, one, making, made)) {
        to.pop_back();
        _hushed = hushed;
        return;
    }
    if (kind.inside == Holds::Any) {
        made.has_children = true;
        inside(said.raw.find("children"), one, depth, making, said.id + ".children", made.children);
    } else if (kind.inside == Holds::Pages) {
        const JsonValue *pages = said.raw.find("pages");
        for (size_t i = 0; pages && i < pages->items.size(); i++) {
            made.pages.emplace_back();
            made.pages[i].label = page_label(pages->items[i], i, said, one, making);
            inside(pages->items[i].find("children"), one, depth, making, said.id + ".pages." + std::to_string(i) + ".children", made.pages[i].children);
        }
    }
    add_checks(said, one, making, to);
    _hushed = hushed;
}

// Says what the checks of the last one there find: where the component takes `validate` by that, and else in words below it (167)
void Engine::add_checks(const Said &said, const Shown &one, Making &making, Entries &to)
{
    if (!said.raw.find("@checks")) {
        return;
    }
    const Verdict found = check(said, one, making.surface, &making);
    to.back().validates = to.back().component == "text_field" || to.back().component == "secret_field" || to.back().component == "unseen_field";
    if (!found.valid && !to.back().validates) {
        to.emplace_back();
        to.back().component = "text";
        to.back().teller = {0, one.key + "#check", said.said, {}};
        to.back().options.add("text", found.why).add("muted", true);
    }
}

// The first check that fails, or that all is well
Verdict Engine::check(const Said &said, const Shown &one, Surface &surface, Making *making, const std::string *instead, const JsonValue *instead_value)
{
    Context context = this->context(surface, one, Sees::All);
    context.instead = instead, context.instead_value = instead_value;
    _touched = false;
    const JsonValue *checks = said.raw.find("@checks");
    for (size_t i = 0; checks && i < checks->items.size(); i++) {
        const JsonValue &condition = *checks->items[i].find("condition"), *words = checks->items[i].find("message");
        const std::string message = words ? words->text : std::string();
        Got got;
        std::string why;
        if (!find(condition, context, got, why)) {
            if (making) {
                note(*making, EXPRESSION, said.id + ".@checks", filled(wrong::BOUND, {{"name", said.id + ".@checks"}, {"why", why}}));
            }
            return {false, message.empty() ? why : message};
        }
        if (making) {
            went_by(*making, said.id + ".@checks");
        }
        if (!got.get() || !is_yes(*got.get())) {
            const JsonValue *own = got.get() ? got.get()->find("message") : nullptr;
            const std::string its = own && own->is(Is::Text) ? own->text : std::string();
            const std::string &first = binding(&condition) && !its.empty() ? its : message, &second = first.empty() ? its : first;
            return {false, second.empty() ? word::CHECK : second};
        }
    }
    return {};
}

// An option as the component takes it, or nothing where nobody said it. `name`: what the agent is told that it is. `plain`: it comes out of the data, where nothing is a path or a call (162).
// `places`: of records, where each was, as those that are none are left out
std::optional<JsonValue> Engine::value(const JsonValue *raw, const Property &property, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain, Sees sees, std::vector<int> *places)
{
    std::optional<JsonValue> found = value_of(raw, property, name, option, one, making, plain, sees, places);
    if (raw && !name.empty()) {
        went_by(making, name);
    }
    return found;
}

std::optional<JsonValue> Engine::value_of(const JsonValue *raw, const Property &property, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain, Sees sees, std::vector<int> *places)
{
    if (!raw) {
        return {};
    }
    if (!plain) {
        _touched = false;
    }
    if (property.type == Type::Options) {
        return raw->is(Is::Object) ? std::optional<JsonValue>(record(*raw, nullptr, property.of, name, option, one, making, false)) : std::nullopt;
    }
    if (property.type == Type::Action) {                        // One out of the data was never looked at
        Checker checker(making.surface.catalog ? &*making.surface.catalog : nullptr);
        checker.value(*raw, *ACTION, "");
        return checker.problems.empty() ? std::optional<JsonValue>(true) : std::nullopt;
    }
    const bool bound = plain || binding(raw) || call_of(raw);
    Got got;
    std::string why;
    if (plain) {
        got.is(raw);
    } else if (!find(*raw, context(making.surface, one, sees), got, why)) {
        note(making, EXPRESSION, name, filled(wrong::BOUND, {{"name", name}, {"why", why}}));
        return {};
    }
    if (!got.get() || got.get()->is(Is::Null)) {
        return {};
    }
    const JsonValue &found = *got.get();
    const Limits &limits = _app.limits;
    const auto bad = [&](const char *what, const Values &with = {}) -> std::optional<JsonValue> { return wrong_bound(making, name, what, with), std::nullopt; };
    // So many of them, and the agent hears that there were more
    const auto some = [&](const JsonValue &all) {
        if (all.items.size() > static_cast<size_t>(limits.items)) {
            note(making, LIMIT, name, count_in(wrong::TOO_MANY_ITEMS, limits.items, name.c_str()));
        }
        return std::min(all.items.size(), static_cast<size_t>(limits.items));
    };
    const auto words = [&](const JsonValue &value) {
        std::string text = as_text(value);
        if (text.size() > static_cast<size_t>(limits.text) && letters_in(text) > limits.text) {
            note(making, LIMIT, name, count_in(wrong::TOO_LONG, limits.text, name.c_str()));
            text = first_letters(text, limits.text) + "…";
        }
        return JsonValue(std::move(text));
    };
    const auto one_of = [&](const JsonValue &value) {
        for (const char *const *text = property.texts; text && *text; text++) {
            if (value.is(Is::Text) && value.text == *text) {
                return true;
            }
        }
        return false;
    };
    const auto all_of_them = [&] {
        std::string all;
        for (const char *const *text = property.texts; text && *text; text++) {
            all += (all.empty() ? "" : ", ") + std::string(*text);
        }
        return all;
    };
    switch (property.type) {
    case Type::String:
    case Type::Date: return words(found);
    case Type::Color: return is_color(as_text(found)) ? std::optional<JsonValue>(found) : bad(what::COLOR);
    case Type::Picture: {
        const std::string address = as_text(found);
        for (const char *kind : {"png", "jpeg", "gif", "webp"}) {
            if (begins_with(address, "data:image/" + std::string(kind) + ";base64,")) {
                return address;
            }
        }
        if (_app.allows_picture && _app.allows_picture(address)) {
            return address;
        }
        note(making, "NOT_ALLOWED", name, filled(wrong::PICTURE, {{"name", name}}));
        return {};
    }
    case Type::Number:
    case Type::Whole: {
        if (property.is(CAN_BE_NONE) && found.is(Is::Text) && found.text.empty()) {
            return found;
        }
        const std::optional<double> number = as_number(found);
        return !number ? bad(what::NUMBER) : JsonValue(property.type == Type::Whole ? std::floor(*number + 0.5) : *number);
    }
    case Type::Bool: return is_yes(found);
    case Type::Strings:
    case Type::Dates: {
        if (!found.is(Is::List)) {
            return bad(what::STRINGS);
        }
        JsonValue all = JsonValue::list();
        const size_t count = some(found);
        for (size_t i = 0; i < count; i++) {
            all.items.push_back(words(found.items[i]));
        }
        return all;
    }
    case Type::Numbers:
    case Type::Wholes:
        return found.is(Is::List) && std::all_of(found.items.begin(), found.items.end(), [&](const JsonValue &each) { return each.is(Is::Number) || (each.is(Is::Null) && property.is(HOLES)); }) ? std::optional<JsonValue>(found) : bad(what::LIST);
    case Type::Rows: {
        if (!found.is(Is::List) || !std::all_of(found.items.begin(), found.items.end(), [](const JsonValue &row) { return row.is(Is::List); })) {
            return bad(what::LIST);
        }
        JsonValue all = JsonValue::list();
        const size_t count = some(found);
        for (size_t i = 0; i < count; i++) {
            all.items.push_back(JsonValue::list());
            const size_t wide = some(found.items[i]);
            for (size_t k = 0; k < wide; k++) {
                all.items.back().items.push_back(words(found.items[i].items[k]));
            }
        }
        return all;
    }
    case Type::Records: {
        if (!found.is(Is::List)) {
            return bad(what::LIST);
        }
        JsonValue all = JsonValue::list();
        const size_t count = some(found);
        for (size_t i = 0; i < count; i++) {
            const std::string at = std::to_string(i);
            if (!found.items[i].is(Is::Object)) {
                wrong_bound(making, name + "." + at, what::OBJECT);
                continue;
            }
            JsonValue made = record(found.items[i], property.fields, nullptr, name + "." + at, option + "/" + at, one, making, bound);
            bool whole = true;
            for (const Property *field = property.fields; field->key; field++) {
                whole = whole && (!field->is(REQUIRED) || made.find(field->option));
            }
            if (whole) {
                all.items.push_back(std::move(made));
                if (places) {
                    places->push_back(static_cast<int>(i));
                }
            }
        }
        return all;
    }
    case Type::Enum: return !bound || one_of(found) ? std::optional<JsonValue>(found) : bad(what::ONE_OF, {{"all", all_of_them()}});
    case Type::Enums:
        return !bound || (found.is(Is::List) && std::all_of(found.items.begin(), found.items.end(), one_of)) ? std::optional<JsonValue>(found) : bad(what::ONE_OF, {{"all", all_of_them()}});
    case Type::Icon: return found.is(Is::Text) && is_icon(found.text) ? std::optional<JsonValue>(found) : bad(what::ICON);
    case Type::Scale: return is_scale(found) ? std::optional<JsonValue>(found) : bad(what::SCALE);
    default: return found;                      // A width and the id of another one: looked at when it came
    }
}

// The fields of a record, or the options of a component that is a part of another one, such as the buttons of what is playing. What a person changes there is kept as well
JsonValue Engine::record(const JsonValue &raw, const Property *fields, const Kind *of, const std::string &name, const std::string &option, const Shown &one, Making &making, bool plain)
{
    JsonValue made = JsonValue::object();
    const auto each = [&](const Property &field) {
        if (!field.option) {
            return true;
        }
        const JsonValue *given = raw.find(field.key);
        std::optional<JsonValue> found = value(given, field, name + "." + field.key, option + "/" + field.option, one, making, plain);
        if (found) {
            made.add(field.option, std::move(*found));
        } else if (field.is(NULLABLE) && given) {
            made.add(field.option, JsonValue());
        }
        return true;
    };
    for (; fields && fields->key; fields++) {
        each(*fields);
    }
    if (!of) {
        return made;
    }
    each_property(*of, each);
    const auto own = making.surface.own.find(one.key);
    if (own != making.surface.own.end()) {
        for (const auto &[key, kept] : own->second) {
            if (begins_with(key, option + "/")) {
                made.at(key.substr(option.size() + 1)) = kept;
            }
        }
    }
    for (const Write *write = of->writes; write && write->on; write++) {
        each_option_of(*write, [&](const char *put) {
            if (raw.find(camel(put))) {
                made.add(write->on, true);
            }
        });
    }
    return made;
}

// Those that name another component get what that one is called here. One that has to have it waits for it
void Engine::point(Entries &all, Making &making)
{
    for (size_t i = 0; i < all.size();) {
        Entry &entry = all[i];
        entry.teller.made = making.surface.made;
        point(entry.children, making);
        for (Entry::Page &page : entry.pages) {
            point(page.children, making);
        }
        bool waits = false;
        if (const Kind *kind = component_named(entry.component)) {
            each_property(*kind, [&](const Property &property) {
                const JsonValue *named = property.type == Type::Component ? entry.options.find(property.option) : nullptr;
                if (!named) {
                    return true;
                }
                const auto shown = making.shown.find(entry.teller.key);
                const std::string ending = shown == making.shown.end() ? std::string() : shown->second.ending, id = named->text;
                erase(entry.options, property.option);
                for (const std::string &key : {joined(id, "/", ending), id}) {      // The one in the same thing of a list, or else the one outside
                    const auto found = making.shown.find(key);
                    if (found != making.shown.end() && !making.surface.closed.count(key)) {
                        entry.options.add(property.option, joined(found->second.id, "-", found->second.ending));
                        entry.points.emplace_back(property.option, key);
                        return true;
                    }
                }
                waits = waits || property.is(REQUIRED);
                return true;
            });
        }
        if (waits) {
            all.erase(all.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            i++;
        }
    }
}

JsonValue to_json(const Entries &entries, const std::function<Verdict(const Entry &)> &validate)
{
    JsonValue all = JsonValue::list();
    for (const Entry &entry : entries) {
        JsonValue one = JsonValue::object();
        one.add("component", entry.component);
        for (const auto &[option, value] : entry.options.members) {
            one.add(option, value);
        }
        if (!entry.called.empty()) {
            one.add("called", entry.called);
        }
        if (entry.validates) {
            const Verdict found = validate ? validate(entry) : Verdict();
            JsonValue verdict = JsonValue::object();
            verdict.add("valid", found.valid);
            if (!found.valid) {
                verdict.add("why", found.why);
            }
            one.add("validate", std::move(verdict));
        }
        if (entry.has_children) {
            one.add("children", to_json(entry.children, validate));
        }
        const Kind *kind = component_named(entry.component);
        if (kind && kind->inside == Holds::Pages) {
            JsonValue pages = JsonValue::list();
            for (const Entry::Page &page : entry.pages) {
                JsonValue each = JsonValue::object();
                pages.items.push_back(std::move(each.add("label", page.label).add("children", to_json(page.children, validate))));
            }
            one.add("pages", std::move(pages));
        }
        all.items.push_back(std::move(one));
    }
    return all;
}

} // namespace arx::a2ui
