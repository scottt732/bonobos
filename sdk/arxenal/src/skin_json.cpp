#include "../skin_json.hpp"

#include <functional>
#include <utility>
#include "../paint.hpp"
#include "json_writer.hpp"

namespace arx {

std::string colour_text(uint32_t rgb)
{
    char text[12];
    snprintf(text, sizeof(text), "#%06X", static_cast<unsigned>(rgb));
    return text;
}

const char *name_of(Surface one)
{
    static const char *const all[] = {"flat", "hairline", "paper", "chunky", "glow", "ink"};
    return all[static_cast<int>(one)];
}

const char *name_of(Track one)
{
    static const char *const all[] = {"solid", "thin", "segments", "hatched"};
    return all[static_cast<int>(one)];
}

const char *name_of(Thumb one)
{
    static const char *const all[] = {"round", "ring", "bar", "square"};
    return all[static_cast<int>(one)];
}

const char *name_of(FocusMark one)
{
    static const char *const all[] = {"ring", "corners", "glow"};
    return all[static_cast<int>(one)];
}

static const char *name_of(Tone one)
{
    static const char *const all[] = {"primary", "neutral", "success", "warning", "danger"};
    return all[static_cast<int>(one)];
}

static const char *name_of(Variant one)
{
    static const char *const all[] = {"solid", "soft", "outline", "ghost"};
    return all[static_cast<int>(one)];
}

static const Tone TONES[] = {Tone::Primary, Tone::Neutral, Tone::Success, Tone::Warning, Tone::Danger};

// Everything that the code makes of a skin's colours, for each ground that something can be on
static void add_derived(Json &all, const Skin &skin)
{
    const Theme theme = {skin, Metrics::of(466, 466, true), {}, {}};
    const Colors &colors = skin.colors;
    const auto line = [&](const char *name, const Look &look) {
        if (look.border) {
            all.add(name, colour_text(look.line));
        }
    };
    // Fill, ink and line, as far as there are any
    const auto look_of = [&](const Look &look, const char *ink = "ink") {
        if (look.filled) {
            all.add("fill", colour_text(look.fill));
        }
        all.add(ink, colour_text(look.ink)), line("line", look);
    };
    const auto edge = [&](const Look &look) {
        if (edge_height(theme) && look.deep && look.filled) {
            all.add("edge", colour_text(lower_edge(look.fill)));
        }
    };
    const auto tones = [&](const char *key, const std::function<uint32_t(Tone)> &color) {
        all.key(key);
        all.open('{');
        for (const Tone tone : TONES) {
            all.add(name_of(tone), colour_text(color(tone)));
        }
        all.close('}');
    };
    all.key("derived");
    all.open('{');
    for (const auto &one : std::vector<std::pair<const char *, uint32_t>>{{"background", colors.background.color}, {"surface", colors.surface.color}, {"raised", colors.raised.color}}) {
        const char *name = one.first;
        const uint32_t ground = one.second;
        all.key(name);
        all.open('{');
        all.add("ground", colour_text(ground));
        all.add("text", colour_text(readable(colors.background.on, ground)));
        all.add("muted", colour_text(readable(colors.muted, ground)));
        for (const auto &[key, at_least] : std::vector<std::pair<const char *, float>>{{"tone_text", 4.5f}, {"tone_mark", 3.0f}}) {
            all.key(key);
            all.open('{');
            for (const Tone tone : TONES) {
                all.add(name_of(tone), colour_text(readable(tone == Tone::Neutral ? colors.muted : theme.tone(tone).color, ground, at_least)));
            }
            all.close('}');
        }
        all.add("outline", colour_text(readable(colors.outline, ground, 3)));
        all.add("outline_faint", colour_text(readable(colors.outline, ground, 2))), all.add("outline_faintest", colour_text(readable(colors.outline, ground, 1.5f)));
        all.add("dividing_line", colour_text(dividing_line(theme, ground))), all.add("picker_line", colour_text(picker_line(theme, ground)));
        all.add("focus", colour_text(readable(colors.focus, ground, 3)));
        all.key("held_fill");
        all.out += skin.states.held_fills ? Json::quoted(colour_text(mix(ground, colors.focus, 16))) : "null";
        all.add("row_pressed", colour_text(row_pressed(theme, ground))), all.add("lightly_pressed", colour_text(lightly_pressed(theme, ground)));
        const Look card = card_look(theme, ground);
        all.key("card");
        all.open('{');
        look_of(card);
        edge(card);
        all.close('}');
        all.add("card_pressed", colour_text(card_pressed(theme, card)));
        all.key("list");
        all.open('{');
        for (const bool inside : {true, false}) {
            const RowColors row = list_colors(theme, ground, inside);
            all.key(inside ? "window" : "beside");
            all.open('{');
            const auto dim = [&](uint32_t color) { return inside ? color : mix(ground, color, list_strength(theme, 1)); };
            if (inside) {
                const Look look = list_window_look(theme, ground);
                if (look.filled) {
                    all.add("fill", colour_text(look.fill));
                }
                line("line", look);
            }
            all.add("text", colour_text(row.text)), all.add("danger", colour_text(row.danger)), all.add("detail", colour_text(row.detail)), all.add("chosen", colour_text(row.mark));
            tones("icon", [&](Tone tone) { return list_icon(theme, tone, ground, inside); });
            if (!inside) {
                all.key("farthest");
                all.open('{');
                all.add("text", colour_text(dim(row.text))), all.add("danger", colour_text(dim(row.danger))), all.add("detail", colour_text(dim(row.detail))), all.add("chosen", colour_text(dim(row.mark)));
                tones("icon", [&](Tone tone) { return dim(list_icon(theme, tone, ground, false)); });
                all.close('}');
            }
            all.close('}');
        }
        all.close('}');
        const Look window = wheel_window_look(theme, ground);
        all.key("wheel");
        all.open('{');
        look_of(window), all.add("next", colour_text(wheel_row(theme, ground, 1 / 1.5f))), all.add("farthest", colour_text(wheel_row(theme, ground, 1)));
        std::vector<std::string> fading;                // For every tenth of the way from its middle to its edge
        for (int i = 0; i <= 10; i++) {
            fading.push_back(colour_text(wheel_row(theme, ground, static_cast<float>(i) / 10)));
        }
        all.add("fading", fading);
        all.close('}');
        for (const bool alert : {true, false}) {
            all.key(alert ? "alert" : "avatar");
            all.open('{');
            for (const Tone tone : TONES) {
                const Look look = alert ? alert_look(theme, tone, ground) : avatar_look(theme, tone, ground);
                all.key(name_of(tone));
                all.open('{');
                look_of(look, alert ? "icon" : "ink");
                if (alert) {
                    all.add("title", colour_text(readable(colors.background.on, look.fill))), all.add("text", colour_text(alert_text(theme, look))), all.add("close", colour_text(readable(colors.muted, look.fill)));
                }
                all.close('}');
            }
            all.close('}');
        }
        all.key("art");
        all.open('{');
        look_of(art_look(theme, ground));
        all.close('}');
        tones("past_bar", [&](Tone tone) { return past_bar(theme, tone, ground); });
        tones("area", [&](Tone tone) { return area_color(theme, tone, ground); });
        // Of what sensors say
        all.key("level_fill");
        all.open('{');
        all.add("primary", colour_text(level_fill(theme, Tone::Primary, ground))), all.add("success", colour_text(level_fill(theme, Tone::Success, ground)));
        all.close('}');
        const HorizonColors horizon = horizon_colors(theme, ground);
        all.key("horizon");
        all.open('{');
        all.add("sky", colour_text(horizon.sky)), all.add("ground", colour_text(horizon.ground)), all.add("on_sky", colour_text(horizon.on_sky)), all.add("on_ground", colour_text(horizon.on_ground)), all.add("wings", colour_text(horizon.wings));
        all.close('}');
        all.key("near_area");
        all.out += skin.one_bit() ? "null" : Json::quoted(colour_text(near_area(theme, ground)));
        all.add("presence_icon", colour_text(readable(skin.one_bit() ? 0 : colors.background.color, skin.one_bit() ? 0xFFFFFF : readable(colors.success.color, ground, 3))));
        std::vector<std::string> shares;
        for (int i = 0; i < SHARE_COLORS; i++) {
            shares.push_back(colour_text(share_color(theme, i, ground)));
        }
        all.add("shares", shares);
        // Of a panel
        all.key("knob");
        all.open('{');
        look_of(knob_look(theme, ground), "notch");
        all.close('}');
        all.key("cell");
        all.open('{');
        const CellColors off = cell_colors(theme, 0, false, 0, ground);
        all.key("off");
        all.open('{');
        all.add("fill", colour_text(off.fill)), all.add("line", colour_text(off.line)), all.add("bar", colour_text(off.bar)), all.add("rest", colour_text(off.rest)), all.add("ink", colour_text(off.ink)), all.add("ring", colour_text(skin.one_bit() ? off.bar : cell_ring(theme, off.fill)));
        all.close('}');
        all.key("on");
        all.open('{');
        for (const Tone tone : TONES) {                 // For every tenth of its amount. The bar has the colour of the ink
            std::vector<std::string> fills, inks, rests, rings;
            for (int i = 0; i <= 10; i++) {
                const CellColors one = cell_colors(theme, tone_color(theme, tone), true, static_cast<float>(i) / 10, ground);
                fills.push_back(colour_text(one.fill)), inks.push_back(colour_text(one.ink)), rests.push_back(colour_text(one.rest)), rings.push_back(colour_text(skin.one_bit() ? one.bar : cell_ring(theme, one.fill)));
            }
            all.key(name_of(tone));
            all.open('{');
            all.add("line", colour_text(cell_colors(theme, tone_color(theme, tone), true, 1, ground).line)), all.add("fill", fills), all.add("ink", inks), all.add("rest", rests), all.add("ring", rings);
            all.close('}');
        }
        all.close('}');
        all.close('}');
        const KeyColors keys = key_colors(theme, ground);
        all.key("keys");
        all.open('{');
        for (const auto &[name, color] : std::vector<std::pair<const char *, uint32_t>>{{"white", keys.white}, {"black", keys.black}, {"line", keys.line}, {"down", keys.down}, {"mark_white", keys.mark_white}, {"mark_black", keys.mark_black}, {"ink_white", keys.ink_white}, {"ink_down", keys.ink_down}, {"gone_white", keys.gone_white}, {"gone_black", keys.gone_black}}) {
            all.add(name, colour_text(color));
        }
        all.close('}');
        const CardColors cards = card_colors(theme, ground);
        all.key("cards");
        all.open('{');
        for (const auto &[name, color] : std::vector<std::pair<const char *, uint32_t>>{{"face", cards.face}, {"line", cards.line}, {"black", cards.black}, {"red", cards.red}, {"back", cards.back}, {"back_mark", cards.back_mark}, {"place", cards.place}}) {
            all.add(name, colour_text(color));
        }
        all.close('}');
        all.key("fader_cap");
        all.open('{');
        for (const Tone tone : TONES) {
            const CapLook cap = cap_look(theme, theme.tone(tone).color, ground);
            all.key(name_of(tone));
            all.open('{');
            all.add("fill", colour_text(cap.fill)), all.add("edge", colour_text(cap.edge)), all.add("line", colour_text(cap.line));
            all.close('}');
        }
        all.close('}');
        all.add("learning", colour_text(skin.one_bit() ? 0xFFFFFF : learning_color(theme, ground)));
        const Look around = control_look(theme, skin.one_bit() ? Variant::Outline : Variant::Soft, Tone::Neutral, 0, ground);
        all.add("no_further", colour_text(no_further(around.ink, theme, around.filled ? around.fill : ground)));
        all.key("controls");
        all.open('{');
        for (const Variant variant : {Variant::Solid, Variant::Soft, Variant::Outline, Variant::Ghost}) {
            all.key(name_of(variant));
            all.open('{');
            for (const Tone tone : TONES) {
                all.key(name_of(tone));
                all.open('{');
                for (const auto &[state_name, state] : std::vector<std::pair<const char *, uint8_t>>{{"normal", 0}, {"pressed", PRESSED}, {"disabled", DISABLED}}) {
                    const Look look = control_look(theme, variant, tone, state, ground);
                    all.key(state_name);
                    all.open('{');
                    look_of(look), edge(look);
                    all.close('}');
                }
                all.close('}');
            }
            all.close('}');
        }
        all.close('}');
        all.close('}');
    }
    all.close('}');
    all.add("track_empty", colour_text(skin.track == Track::Thin ? colors.outline : colors.raised.color));
    // What is over everything, or is the same on every ground
    all.key("anywhere");
    all.open('{');
    const Scrim over = scrim(theme);
    all.key("scrim");
    all.open('{');
    all.add("color", colour_text(over.color)), all.add("percent", over.percent);
    all.close('}');
    const Look toast = toast_look(theme);
    all.key("toast");
    all.open('{');
    look_of(toast), all.add("action", colour_text(readable(colors.primary.color, toast.fill)));
    tones("icon", [&](Tone tone) { return readable(tone_color(theme, tone), toast.fill, 3); });
    all.close('}');
    all.key("hint");
    all.open('{');
    look_of(hint_look(theme));
    all.close('}');
    all.key("switch");
    all.open('{');
    for (const bool on : {true, false}) {
        all.key(on ? "on" : "off");
        all.open('{');
        look_of(switch_look(theme, on), "knob");
        all.close('}');
    }
    all.close('}');
    all.add("position_handle", colour_text(position_handle(theme)));
    all.key("skeleton");
    all.open('{');
    all.add("from", colour_text(skeleton_color(theme, 0))), all.add("to", colour_text(skeleton_color(theme, SWELLS)));
    all.close('}');
    all.key("shade");
    if (const Shade shade = shade_of(skin); shade.percent) {
        all.open('{');
        all.add("color", shade.own ? std::string("fill") : colour_text(shade.color)), all.add("percent", shade.percent), all.add("width", shade.width), all.add("down", shade.down);
        all.close('}');
    } else {
        all.out += "null";
    }
    all.key("focus_glow");
    if (const Glow glow = glow_of(skin, false), held = glow_of(skin, true); glow.percent) {
        all.open('{');
        all.add("color", colour_text(glow.color)), all.add("percent", glow.percent), all.add("width", glow.width), all.add("line", glow.line);
        all.add("percent_held", held.percent), all.add("width_held", held.width), all.add("line_held", held.line);
        all.close('}');
    } else {
        all.out += "null";
    }
    all.key("thumb_shade");
    if (const ThumbShade shade = thumb_shade(skin); shade.percent) {
        all.open('{');
        all.add("color", colour_text(shade.color)), all.add("percent", shade.percent), all.add("down", shade.down);
        all.close('}');
    } else {
        all.out += "null";
    }
    all.key("tab_shine");
    if (const Shine shine = tab_shine(skin); shine.percent) {
        all.open('{');
        all.add("percent", shine.percent), all.add("height", shine.height);
        all.close('}');
    } else {
        all.out += "null";
    }
    all.close('}');
}

std::string to_json(const std::string &id, const Skin &skin)
{
    Json all;
    // Names every member, so that this doesn't compile when a skin gets another one
    const auto &[name, colors, surface, track, thumb, states, control_round, card_radius, stroke, track_width, density, capitals, motion] = skin;
    const auto &[background, on_it, raised, primary, success, warning, danger, muted, outline, focus] = colors;
    const auto &[mark, held_fills, pressed_mix, disabled_opa] = states;
    const auto &[quick, normal, slow, springy] = motion;
    all.open('{');
    all.add("id", id);
    all.add("name", name);
    all.key("colors");
    all.open('{');
    const std::pair<const char *, const Role &> roles[] = {{"background", background}, {"surface", on_it}, {"raised", raised}, {"primary", primary},
                                                          {"success", success}, {"warning", warning}, {"danger", danger}};
    for (const auto &[role, pair] : roles) {
        all.key(role);
        all.open('{');
        all.add("color", colour_text(pair.color)), all.add("on", colour_text(pair.on));
        all.close('}');
    }
    all.add("muted", colour_text(muted));
    all.add("outline", colour_text(outline));
    all.add("focus", colour_text(focus));
    all.close('}');
    all.add("surface", name_of(surface));
    all.add("track", name_of(track));
    all.add("thumb", name_of(thumb));
    all.key("states");
    all.open('{');
    all.add("focus", name_of(mark));
    all.add("held_fills", held_fills);
    all.add("pressed_mix", static_cast<int>(pressed_mix));
    all.add("disabled_opa", static_cast<int>(disabled_opa));
    all.close('}');
    all.add("control_round", static_cast<int>(control_round));
    all.add("card_radius", static_cast<int>(card_radius));
    all.add("stroke", static_cast<int>(stroke));
    all.add("track_width", static_cast<int>(track_width));
    all.add("density", static_cast<int>(density));
    all.add("capitals", capitals);
    all.key("motion");
    all.open('{');
    all.add("quick", static_cast<int>(quick));
    all.add("normal", static_cast<int>(normal));
    all.add("slow", static_cast<int>(slow));
    all.add("springy", springy);
    all.close('}');
    all.add("one_bit", skin.one_bit());
    add_derived(all, skin);
    all.close('}');
    return all.out;
}

std::string skins_file(const std::string &generated_by, const std::vector<std::string> &skins)
{
    Json all;
    all.open('{');
    all.add("v", CATALOGUE_VERSION), all.add("generated_by", generated_by);
    all.key("skins");
    all.open('[');
    for (const std::string &one : skins) {
        all.raw(one);
    }
    all.close(']');
    all.close('}');
    return all.out;
}

} // namespace arx
