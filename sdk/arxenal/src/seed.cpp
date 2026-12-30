#include "../seed.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <type_traits>
#include "../colour_math.hpp"
#include "../skin_json.hpp"
#include "json_reader.hpp"

namespace arx {

using Text = JsonValue::Kind;

// --- Names --------------------------------------------------------------------------------------------------------

Constants<SeedColorName> seed_colors()
{
    static constexpr SeedColorName all[] = {
        {"page", &SeedColors::page, "behind everything"},
        {"card", &SeedColors::card, "cards and lists"},
        {"raised", &SeedColors::raised, "controls, and what lies on a card"},
        {"text", &SeedColors::text, "text on all three"},
        {"accent", &SeedColors::accent, "what matters most, and what is on"},
        {"danger", &SeedColors::danger, "what can't be undone, and errors"},
        {"good", &SeedColors::good, "what went well"},
        {"warning", &SeedColors::warning, "what to look at"},
        {"muted", &SeedColors::muted, "text of less importance"},
        {"line", &SeedColors::line, "borders and dividers"},
        {"focus", &SeedColors::focus, "the mark on what the dial or a key would press"},
        {"on_accent", &SeedColors::on_accent, "text on the accent"},
        {"on_danger", &SeedColors::on_danger, "text on danger"},
        {"on_good", &SeedColors::on_good, "text on good"},
        {"on_warning", &SeedColors::on_warning, "text on warning"},
    };
    return all;
}

Constants<SeedNumberName> seed_numbers()
{
    using Unit = SeedNumberName::Unit;
    static constexpr SeedNumberName all[] = {
        {"font.small", &Seed::font_small, 6, 255, Unit::Pixels},
        {"font.text", &Seed::font_text, 6, 255, Unit::Pixels},
        {"font.title", &Seed::font_title, 6, 255, Unit::Pixels},
        {"font.display", &Seed::font_display, 6, 255, Unit::Pixels},
        {"corners.controls", &Seed::corners_controls, 0, 100, Unit::Percent},
        {"corners.cards", &Seed::corners_cards, 0, 233, Unit::Pixels},
        {"line", &Seed::line, 1, 32, Unit::Pixels},
        {"spacing", &Seed::spacing, 50, 200, Unit::Percent},
        {"details.track_width", &Seed::track_width, 1, 64, Unit::Pixels},
        {"details.pressed", &Seed::pressed, 0, 100, Unit::Percent},
        {"details.disabled", &Seed::disabled, 0, 100, Unit::Percent},
        {"details.motion.quick", &Seed::quick, 0, 5000, Unit::Milliseconds},
        {"details.motion.normal", &Seed::normal, 0, 5000, Unit::Milliseconds},
        {"details.motion.slow", &Seed::slow, 0, 5000, Unit::Milliseconds},
    };
    return all;
}

// A shape is what one of the kit's skins has besides its colours, so none of it is written down again
static const std::vector<std::string> &shapes()
{
    static const std::vector<std::string> all = {"filled", "paper", "hairline", "bubble", "ink", "console"};       // In the order of Skins::at()
    return all;
}

static std::vector<std::string> tracks()
{
    return {name_of(Track::Solid), name_of(Track::Thin), name_of(Track::Segments), name_of(Track::Hatched)};
}

static std::vector<std::string> thumbs()
{
    return {name_of(Thumb::Round), name_of(Thumb::Ring), name_of(Thumb::Bar), name_of(Thumb::Square)};
}

static std::vector<std::string> marks()
{
    return {name_of(FocusMark::Ring), name_of(FocusMark::Corners), name_of(FocusMark::Glow)};
}

static int place_of(const std::vector<std::string> &all, const std::string &name)
{
    const auto at = std::find(all.begin(), all.end(), name);
    return at == all.end() ? -1 : static_cast<int>(at - all.begin());
}

static std::string one_of(const std::vector<std::string> &all)
{
    std::string text;
    for (size_t i = 0; i < all.size(); i++) {
        text += (i == 0 ? "" : i + 1 == all.size() ? " or " : ", ") + all[i];
    }
    return text;
}

// --- Reading ------------------------------------------------------------------------------------------------------

// Goes through an object once, and says what it doesn't know
class SeedReader {
public:
    SeedRead read(const std::string &json)
    {
        const JsonRead file = read_json(json);
        if (!file.error.empty()) {
            wrong("It isn't JSON. " + file.error);
        } else if (!file.value.is(Text::Object)) {
            wrong(std::string("A seed is an object, and this is ") + file.value.what());
        } else {
            all(file.value);
        }
        return std::move(_out);
    }

private:
    void wrong(std::string words) { _out.wrong.push_back(std::move(words)); }

    bool expect(const std::string &path, const JsonValue &value, Text kind, const char *what)
    {
        if (!value.is(kind)) {
            wrong(path + " has to be " + what + ", and is " + value.what());
        }
        return value.is(kind);
    }

    void known(const std::string &path, const JsonValue &in, const std::vector<std::string> &names)
    {
        for (const auto &member : in.members) {
            if (place_of(names, member.first) < 0) {
                wrong(path + member.first + " isn't a part of a seed. " + (path.empty() ? "A seed" : path.substr(0, path.size() - 1)) + " can have " + one_of(names));
            }
        }
    }

    void text(const JsonValue &in, const char *name, const std::string &path, std::string &to)
    {
        if (const JsonValue *value = in.find(name); value && expect(path + name, *value, Text::Text, "a text")) {
            to = value->text;
        }
    }

    void choice(const JsonValue &in, const char *name, const std::string &path, const std::vector<std::string> &all, std::string &to)
    {
        std::string given;
        text(in, name, path, given);
        if (!given.empty() && place_of(all, given) < 0) {
            wrong(path + name + " is \"" + given + "\", and can be " + one_of(all));
        } else if (!given.empty()) {
            to = given;
        }
    }

    void flag(const JsonValue &in, const char *name, const std::string &path, std::optional<bool> &to)
    {
        if (const JsonValue *value = in.find(name); value && expect(path + name, *value, Text::Bool, "true or false")) {
            to = value->on;
        }
    }

    // All numbers, wherever they are
    void numbers(const JsonValue &file)
    {
        for (const SeedNumberName &one : seed_numbers()) {
            const std::string path = one.name;
            const JsonValue *value = &file;
            for (size_t from = 0; value && from <= path.size();) {
                const size_t dot = std::min(path.find('.', from), path.size());
                value = value->find(path.substr(from, dot - from));
                from = dot + 1;
            }
            if (!value || !expect(path, *value, Text::Number, "a number")) {
                continue;
            }
            if (value->number != std::floor(value->number) || value->number < one.least || value->number > one.most) {
                wrong(path + " is " + number_text(value->number) + ", and has to be a whole number from " + std::to_string(one.least) + " to " + std::to_string(one.most));
                continue;
            }
            _out.seed.*one.at = static_cast<int>(value->number);
        }
    }

    void form(const JsonValue &file, const char *name, std::optional<SeedColors> &to)
    {
        const JsonValue *in = file.find(name);
        if (!in || !expect(name, *in, Text::Object, "an object with colours")) {
            return;
        }
        to.emplace();
        std::vector<std::string> names;
        const std::string path = std::string(name) + ".";
        for (const SeedColorName &one : seed_colors()) {
            names.push_back(one.name);
            const JsonValue *value = in->find(one.name);
            if (!value) {
                continue;
            }
            uint32_t rgba = 0;
            const bool fine = value->is(Text::Text) && !value->text.empty() && value->text[0] == '#' && colour::parse(value->text, rgba);
            if (!fine) {
                wrong(path + one.name + (value->is(Text::Text) ? " is \"" + value->text + "\", which" : std::string(" is ") + value->what() + ", which") + " isn't a colour. Write it as \"#3D9BFF\"");
            } else if (colour::alpha_of(rgba) != 255) {
                wrong(path + one.name + " can be seen through, and the colours of a skin can't. Write the colour that is seen in the end");
            } else {
                *to.*one.at = colour::rgb_of(rgba);
            }
        }
        known(path, *in, names);
        for (const char *needed : {"page", "accent"}) {
            if (!in->find(needed)) {
                wrong(path + needed + " is missing. Everything else can be left out, but not that");
            }
        }
    }

    void all(const JsonValue &file)
    {
        Seed &seed = _out.seed;
        known("", file, {"$schema", "v", "id", "name", "shape", "font", "corners", "line", "spacing", "dark", "light", "details"});
        const JsonValue *v = file.find("v");
        if (!v || !v->is(Text::Number) || v->number != 1) {
            wrong("v has to be 1. That is the version of what a seed can say");
        }
        text(file, "id", "", seed.id);
        text(file, "name", "", seed.name);
        const bool named = !seed.id.empty() && seed.id[0] >= 'a' && seed.id[0] <= 'z' && seed.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
        if (!named) {
            wrong("id has to be there, begin with a small letter, and have only small letters, digits and _. It names the file, and the skin in code");
        }
        if (seed.name.empty()) {
            wrong("name is missing. It is what people call the skin");
        }
        choice(file, "shape", "", shapes(), seed.shape);
        for (const char *name : {"corners", "details", "font"}) {
            if (const JsonValue *in = file.find(name)) {
                expect(name, *in, Text::Object, "an object");
            }
        }
        if (const JsonValue *corners = file.find("corners")) {
            known("corners.", *corners, {"controls", "cards"});
        }
        if (const JsonValue *font = file.find("font")) {
            known("font.", *font, {"name", "small", "text", "title", "display"});
            text(*font, "name", "font.", seed.font);
        }
        if (const JsonValue *details = file.find("details")) {
            known("details.", *details, {"track", "track_width", "thumb", "focus", "held_fills", "pressed", "disabled", "capitals", "quiet_line", "motion"});
            choice(*details, "track", "details.", tracks(), seed.track);
            choice(*details, "thumb", "details.", thumbs(), seed.thumb);
            choice(*details, "focus", "details.", marks(), seed.focus);
            flag(*details, "held_fills", "details.", seed.held_fills);
            flag(*details, "capitals", "details.", seed.capitals);
            std::optional<bool> quiet;
            flag(*details, "quiet_line", "details.", quiet);
            seed.quiet_line = quiet.value_or(false);
            if (const JsonValue *motion = details->find("motion"); motion && expect("details.motion", *motion, Text::Object, "an object")) {
                known("details.motion.", *motion, {"quick", "normal", "slow", "springy"});
                flag(*motion, "springy", "details.motion.", seed.springy);
            }
        }
        numbers(file);
        form(file, "dark", seed.dark);
        form(file, "light", seed.light);
        if (!file.find("dark") && !file.find("light")) {
            wrong("Neither dark nor light is there. A seed needs the colours of one form at least");
        }
    }

    SeedRead _out;
};

SeedRead read_seed(const std::string &json)
{
    return SeedReader().read(json);
}

std::string to_json(const Seed &seed)
{
    JsonValue file = JsonValue::object();
    file.add("v", 1).add("id", seed.id).add("name", seed.name).add("shape", seed.shape);
    const auto numbers = [&](const std::string &under) {
        for (const SeedNumberName &one : seed_numbers()) {
            const std::string path = one.name;
            if (!(seed.*one.at) || path.compare(0, under.size(), under) != 0) {
                continue;
            }
            JsonValue *in = &file;
            size_t from = 0;
            for (size_t dot = path.find('.'); dot != std::string::npos; from = dot + 1, dot = path.find('.', from)) {
                in = &in->at(path.substr(from, dot - from));
                in->kind = Text::Object;
            }
            in->add(path.substr(from), *(seed.*one.at));
        }
    };
    if (!seed.font.empty()) {
        file.add("font", JsonValue::object().add("name", seed.font));
    }
    for (const char *under : {"font.", "corners.", "line", "spacing"}) {
        numbers(under);
    }
    for (const bool dark : {true, false}) {
        const std::optional<SeedColors> &colors = dark ? seed.dark : seed.light;
        if (!colors) {
            continue;
        }
        JsonValue &in = file.at(dark ? "dark" : "light");
        in = JsonValue::object();
        for (const SeedColorName &one : seed_colors()) {
            if (*colors.*one.at) {
                in.add(one.name, colour_text(*(*colors.*one.at)));
            }
        }
    }
    JsonValue details = JsonValue::object();
    const auto put = [&](const char *name, const std::string &text) {
        if (!text.empty()) {
            details.add(name, text);
        }
    };
    put("track", seed.track), put("thumb", seed.thumb), put("focus", seed.focus);
    if (seed.held_fills) {
        details.add("held_fills", *seed.held_fills);
    }
    if (seed.capitals) {
        details.add("capitals", *seed.capitals);
    }
    if (seed.quiet_line) {
        details.add("quiet_line", true);
    }
    if (seed.springy) {
        details.at("motion") = JsonValue::object().add("springy", *seed.springy);
    }
    if (!details.members.empty()) {
        file.add("details", details);
    }
    numbers("details.");
    return write_json(file);
}

// --- What follows from it -----------------------------------------------------------------------------------------

static Skin shape_of(const Seed &seed)
{
    return Skins::at(std::max(0, place_of(shapes(), seed.shape)));
}

// Moved toward the text, which is what can be read on all three grounds, only as far as it has to be
static uint32_t readable_on_all(uint32_t color, const Colors &colors, float at_least)
{
    for (int percent = 0; percent < 100; percent += 5) {
        const uint32_t now = mix(color, colors.background.on, percent);
        if (contrast(now, colors.background.color) >= at_least && contrast(now, colors.surface.color) >= at_least && contrast(now, colors.raised.color) >= at_least) {
            return now;
        }
    }
    return colors.background.on;
}

Skin skin_of(const Seed &seed, bool dark)
{
    Skin skin = shape_of(seed);
    const Colors shape = skin.colors;
    const SeedColors &given = seed.colors(dark);
    Colors &c = skin.colors;
    // The grounds. A shape whose own skin has only lines on one ground stays with one
    const uint32_t page = given.page.value_or(0), text = given.text.value_or(colour::ink_on(page));
    c.background = {page, text};
    c.surface = {given.card.value_or(shape.surface.color == shape.background.color ? page : dark ? mix(page, text, 9) : mix(page, 0xFFFFFF, 80)), text};
    c.raised = {given.raised.value_or(shape.raised.color == shape.background.color ? page : mix(page, text, dark ? 17 : 10)), text};
    // What says something. With one bit there is only one colour to say it with
    const uint32_t accent = given.accent.value_or(text);
    const auto role = [](const std::optional<uint32_t> &color, const std::optional<uint32_t> &on, const Role &otherwise) {
        return Role{color.value_or(otherwise.color), on.value_or(color ? colour::ink_on(*color) : otherwise.on)};
    };
    c.primary = role(accent, given.on_accent, {});
    const Colors usual = skin.one_bit() ? Colors{{}, {}, {}, c.primary, c.primary, c.primary, c.primary, 0, 0, 0} : dark ? graphite().colors : paper().colors;
    const auto seen = [&](const Role &one) {        // The usual one, as far as it can be seen here
        const uint32_t color = readable_on_all(one.color, c, 3);
        return color == one.color ? one : Role{color, colour::ink_on(color)};
    };
    c.danger = role(given.danger, given.on_danger, seen(usual.danger));
    c.success = role(given.good, given.on_good, seen(usual.success));
    c.warning = role(given.warning, given.on_warning, seen(usual.warning));
    // What is weaker than text, as weak as it may be
    c.muted = given.muted.value_or(skin.one_bit() ? text : readable_on_all(mix(text, page, 35), c, 4.5f));
    c.outline = given.line.value_or(skin.one_bit() ? text : seed.quiet_line ? mix(page, text, 25) : readable_on_all(mix(page, text, 40), c, 3));
    c.focus = given.focus.value_or(readable_on_all(accent, c, 3));

    const auto number = [](auto &to, const std::optional<int> &from) { to = from ? static_cast<std::decay_t<decltype(to)>>(*from) : to; };
    number(skin.control_round, seed.corners_controls), number(skin.card_radius, seed.corners_cards);
    number(skin.stroke, seed.line), number(skin.density, seed.spacing), number(skin.track_width, seed.track_width);
    number(skin.states.pressed_mix, seed.pressed), number(skin.states.disabled_opa, seed.disabled);
    number(skin.motion.quick, seed.quick), number(skin.motion.normal, seed.normal), number(skin.motion.slow, seed.slow);
    skin.motion.springy = seed.springy.value_or(skin.motion.springy);
    skin.states.held_fills = seed.held_fills.value_or(skin.states.held_fills);
    skin.capitals = seed.capitals.value_or(skin.capitals);
    if (const int at = place_of(tracks(), seed.track); at >= 0) {
        skin.track = static_cast<Track>(at);
    }
    if (const int at = place_of(thumbs(), seed.thumb); at >= 0) {
        skin.thumb = static_cast<Thumb>(at);
    }
    if (const int at = place_of(marks(), seed.focus); at >= 0) {
        skin.states.focus = static_cast<FocusMark>(at);
    }
    skin.name = seed.name.c_str();
    return skin;
}

std::string skin_id(const Seed &seed, bool dark)
{
    return seed.dark && seed.light ? seed.id + (dark ? "_dark" : "_light") : seed.id;
}

std::string skin_name(const Seed &seed, bool dark)
{
    return seed.dark && seed.light ? seed.name + (dark ? " (dark)" : " (light)") : seed.name;
}

Seed seed_of(const std::string &id, const Skin &skin, bool everything)
{
    Seed seed;
    seed.id = id;
    seed.name = skin.name;
    for (int i = 0; i < Skins::COUNT; i++) {
        seed.shape = Skins::at(i).surface == skin.surface ? shapes()[static_cast<size_t>(i)] : seed.shape;
    }
    const Skin shape = shape_of(seed);
    const Colors &c = skin.colors;
    SeedColors &to = (is_dark(skin) ? seed.dark : seed.light).emplace();
    to = {c.background.color, c.surface.color, c.raised.color, c.background.on, c.primary.color, c.danger.color, c.success.color, c.warning.color,
          c.muted, c.outline, c.focus, c.primary.on, c.danger.on, c.success.on, c.warning.on};
    seed.corners_controls = skin.control_round, seed.corners_cards = skin.card_radius, seed.line = skin.stroke, seed.spacing = skin.density;
    const auto unlike = [&](auto &at, auto is, auto usual) {
        if (everything || is != usual) {
            at = is;
        }
    };
    unlike(seed.track_width, skin.track_width, shape.track_width);
    unlike(seed.pressed, skin.states.pressed_mix, shape.states.pressed_mix), unlike(seed.disabled, skin.states.disabled_opa, shape.states.disabled_opa);
    unlike(seed.quick, skin.motion.quick, shape.motion.quick), unlike(seed.normal, skin.motion.normal, shape.motion.normal), unlike(seed.slow, skin.motion.slow, shape.motion.slow);
    unlike(seed.springy, skin.motion.springy, shape.motion.springy), unlike(seed.capitals, skin.capitals, shape.capitals), unlike(seed.held_fills, skin.states.held_fills, shape.states.held_fills);
    unlike(seed.track, name_of(skin.track), name_of(shape.track)), unlike(seed.thumb, name_of(skin.thumb), name_of(shape.thumb)), unlike(seed.focus, name_of(skin.states.focus), name_of(shape.states.focus));
    for (const uint32_t ground : {c.background.color, c.surface.color, c.raised.color}) {
        seed.quiet_line = seed.quiet_line || contrast(c.outline, ground) < 3;
    }
    return seed;
}

// --- What can't be read -------------------------------------------------------------------------------------------

std::optional<uint32_t> nearest(uint32_t color, const std::vector<uint32_t> &grounds, float at_least)
{
    const auto does = [&](uint32_t one) {
        return std::all_of(grounds.begin(), grounds.end(), [&](uint32_t ground) { return contrast(one, ground) >= at_least; });
    };
    if (does(color)) {
        return color;
    }
    const colour::Hsl from = colour::to_hsl(color);
    constexpr int STEPS = 512;
    for (int i = 1; i <= STEPS; i++) {
        for (const float light : {from.l + static_cast<float>(i) / STEPS, from.l - static_cast<float>(i) / STEPS}) {
            const uint32_t now = colour::from_hsl({from.h, from.s, std::clamp(light, 0.0f, 1.0f)});
            if (does(now)) {
                return now;
            }
        }
    }
    return std::nullopt;
}

std::vector<HardToSee> hard_to_see(const Seed &seed)
{
    std::vector<HardToSee> all;
    for (const bool dark : {true, false}) {
        if (!(dark ? seed.dark : seed.light)) {
            continue;
        }
        const Colors c = skin_of(seed, dark).colors;
        const auto look = [&](const char *name, uint32_t color, const std::vector<std::pair<const char *, uint32_t>> &grounds, float needed) {
            std::vector<uint32_t> every;
            for (const auto &one : grounds) {
                every.push_back(one.second);
            }
            const std::optional<uint32_t> better = nearest(color, every, needed);
            for (const auto &[ground, on] : grounds) {
                const float measured = contrast(color, on);
                if (measured < needed) {
                    all.push_back({dark, name, ground, color, on, measured, needed, better ? better : nearest(color, {on}, needed), better.has_value()});
                }
            }
        };
        const std::vector<std::pair<const char *, uint32_t>> grounds = {{"page", c.background.color}, {"card", c.surface.color}, {"raised", c.raised.color}};
        look("text", c.background.on, grounds, 4.5f);
        look("muted", c.muted, grounds, 3);
        if (!seed.quiet_line) {
            look("line", c.outline, grounds, 3);
        }
        look("focus", c.focus, grounds, 3);
        // The edge of a control that is filled is where its colour ends
        look("accent", c.primary.color, grounds, 3), look("danger", c.danger.color, grounds, 3), look("good", c.success.color, grounds, 3), look("warning", c.warning.color, grounds, 3);
        look("on_accent", c.primary.on, {{"accent", c.primary.color}}, 4.5f);
        look("on_danger", c.danger.on, {{"danger", c.danger.color}}, 4.5f);
        look("on_good", c.success.on, {{"good", c.success.color}}, 4.5f);
        look("on_warning", c.warning.on, {{"warning", c.warning.color}}, 4.5f);
    }
    return all;
}

// Never rounded up to what it should have been
static std::string measure_text(float contrast)
{
    char text[16];
    snprintf(text, sizeof(text), "%.2f", std::floor(static_cast<double>(contrast) * 100) / 100);
    return text;
}

std::string HardToSee::words() const
{
    const std::string form = dark ? "dark." : "light.";
    std::string all = form + color + " " + colour_text(is) + " on " + form + ground + " " + colour_text(on) + " measures " + measure_text(measured) + " and needs " + number_text(static_cast<double>(needed)) + ". ";
    if (better && everywhere) {
        all += "The nearest that would do is " + colour_text(*better);
    } else if (better) {
        all += "On this ground alone " + colour_text(*better) + " would do, but no lightness of this colour does on all three: bring page, card and raised closer together";
    } else {
        all += "No lightness of this colour would do: change " + form + ground;
    }
    if (color == "line") {
        all += ". If it only decorates, say so with \"quiet_line\": true in details";
    }
    return all;
}

// --- Loading ------------------------------------------------------------------------------------------------------

bool is_dark(const Skin &skin)
{
    return colour::ink_on(skin.colors.background.color) == 0xFFFFFF;
}

const NamedSkin *LoadedSkins::for_dark(bool dark) const
{
    for (const NamedSkin &one : all) {
        if (is_dark(one.skin()) == dark) {
            return &one;
        }
    }
    return all.empty() ? nullptr : &all.front();
}

// One of skins.json. Says the first thing that is wrong
class SkinReader {
public:
    explicit SkinReader(const JsonValue &from) : _from(from) {}

    std::optional<NamedSkin> read(std::string &error)
    {
        Skin skin = {};
        Colors &c = skin.colors;
        const std::pair<const char *, Role *> roles[] = {{"background", &c.background}, {"surface", &c.surface}, {"raised", &c.raised}, {"primary", &c.primary}, {"success", &c.success}, {"warning", &c.warning}, {"danger", &c.danger}};
        for (const auto &[name, role] : roles) {
            const std::string path = std::string("colors.") + name;
            role->color = color(path + ".color");
            role->on = color(path + ".on");
        }
        c.muted = color("colors.muted"), c.outline = color("colors.outline"), c.focus = color("colors.focus");
        skin.surface = static_cast<Surface>(choice("surface", {name_of(Surface::Flat), name_of(Surface::Hairline), name_of(Surface::Paper), name_of(Surface::Chunky), name_of(Surface::Glow), name_of(Surface::Ink)}));
        skin.track = static_cast<Track>(choice("track", tracks()));
        skin.thumb = static_cast<Thumb>(choice("thumb", thumbs()));
        skin.states.focus = static_cast<FocusMark>(choice("states.focus", marks()));
        skin.states.held_fills = flag("states.held_fills");
        skin.states.pressed_mix = static_cast<uint8_t>(number("states.pressed_mix", 100));
        skin.states.disabled_opa = static_cast<uint8_t>(number("states.disabled_opa", 100));
        skin.control_round = static_cast<uint8_t>(number("control_round", 100));
        skin.card_radius = static_cast<uint8_t>(number("card_radius", 255));
        skin.stroke = static_cast<uint8_t>(number("stroke", 255));
        skin.track_width = static_cast<uint8_t>(number("track_width", 255));
        skin.density = static_cast<uint8_t>(number("density", 255));
        skin.capitals = flag("capitals");
        skin.motion.quick = static_cast<uint16_t>(number("motion.quick", 65535));
        skin.motion.normal = static_cast<uint16_t>(number("motion.normal", 65535));
        skin.motion.slow = static_cast<uint16_t>(number("motion.slow", 65535));
        skin.motion.springy = flag("motion.springy");
        const JsonValue *id = get("id", Text::Text), *name = get("name", Text::Text);
        error = _error;
        if (!_error.empty() || !id || !name) {
            return std::nullopt;
        }
        return NamedSkin(id->text, name->text, skin);
    }

private:
    const JsonValue *get(const std::string &path, Text kind)
    {
        const JsonValue *value = &_from;
        for (size_t from = 0; value && from <= path.size();) {
            const size_t dot = std::min(path.find('.', from), path.size());
            value = value->find(path.substr(from, dot - from));
            from = dot + 1;
        }
        if (!value || !value->is(kind)) {
            wrong(path + (value ? std::string(" can't be ") + value->what() : std::string(" is missing")));
            return nullptr;
        }
        return value;
    }

    void wrong(const std::string &words) { _error = _error.empty() ? words : _error; }

    uint32_t color(const std::string &path)
    {
        const JsonValue *value = get(path, Text::Text);
        uint32_t rgba = 0;
        if (value && (!colour::parse(value->text, rgba) || colour::alpha_of(rgba) != 255)) {
            wrong(path + " is \"" + value->text + "\", which isn't a colour such as #3D9BFF");
        }
        return colour::rgb_of(rgba);
    }

    int choice(const std::string &path, const std::vector<std::string> &all)
    {
        const JsonValue *value = get(path, Text::Text);
        const int at = value ? place_of(all, value->text) : 0;
        if (at < 0) {
            wrong(path + " is \"" + value->text + "\", and can be " + one_of(all));
        }
        return std::max(0, at);
    }

    bool flag(const std::string &path)
    {
        const JsonValue *value = get(path, Text::Bool);
        return value && value->on;
    }

    int number(const std::string &path, int most)
    {
        const JsonValue *value = get(path, Text::Number);
        if (!value) {
            return 0;
        }
        if (value->number != std::floor(value->number) || value->number < 0 || value->number > most) {
            wrong(path + " has to be a whole number from 0 to " + std::to_string(most));
            return 0;
        }
        return static_cast<int>(value->number);
    }

    const JsonValue &_from;
    std::string _error;
};

LoadedSkins load_skins(const std::string &json)
{
    LoadedSkins out;
    const JsonRead file = read_json(json);
    if (!file.error.empty()) {
        out.error = "It isn't JSON. " + file.error;
        return out;
    }
    const JsonValue *skins = file.value.find("skins");
    if (!skins && !file.value.find("colors")) {
        const SeedRead read = read_seed(json);
        if (!read.wrong.empty()) {
            out.error = read.wrong.front();
            return out;
        }
        for (const bool dark : {true, false}) {
            if (dark ? read.seed.dark : read.seed.light) {
                out.all.emplace_back(skin_id(read.seed, dark), skin_name(read.seed, dark), skin_of(read.seed, dark));
            }
        }
        return out;
    }
    std::vector<JsonValue> alone = {file.value};
    for (const JsonValue &one : skins ? skins->items : alone) {
        std::string error;
        std::optional<NamedSkin> skin = SkinReader(one).read(error);
        if (!skin) {
            const JsonValue *id = one.find("id");       // By its name, as there may be many in a file
            out.error = "skin " + std::to_string(out.all.size() + 1) + (id && id->is(Text::Text) && !id->text.empty() ? ", " + id->text : std::string()) + ": " + error;
            out.all.clear();
            return out;
        }
        out.all.push_back(std::move(*skin));
    }
    if (out.all.empty()) {
        out.error = "There is no skin in it";
    }
    return out;
}

} // namespace arx
