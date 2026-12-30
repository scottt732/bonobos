#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "constants.hpp"
#include "theme.hpp"

// A skin of one's own, from a small file: ../catalogue/skin.seed.schema.json. Nothing else in the kit needs this.
//   const LoadedSkins mine = load_skins(text);         // A seed, or what arxenal-skin made of one
//   if (mine) { stage->set_skin(mine.for_dark(true)->skin()); }
namespace arx {

// What a seed says of one form. What it leaves out follows from the rest: skin_of()
struct SeedColors {
    std::optional<uint32_t> page, card, raised, text;       // The grounds, and what is written on them
    std::optional<uint32_t> accent, danger, good, warning;
    std::optional<uint32_t> muted, line, focus;
    std::optional<uint32_t> on_accent, on_danger, on_good, on_warning;
};

// The names are those of the file. Numbers are pixels on a 466 pixel screen, or percent
struct Seed {
    std::string id{}, name{};
    std::string shape = "filled";
    std::optional<SeedColors> dark{}, light{};              // One of them at least
    std::string font{};                                     // Its name. The app brings it
    std::optional<int> font_small{}, font_text{}, font_title{}, font_display{};
    std::optional<int> corners_controls{}, corners_cards{}, line{}, spacing{};
    // For who wants to be exact. Otherwise as the shape has them
    std::string track{}, thumb{}, focus{};                  // Empty: as the shape
    std::optional<int> track_width{}, pressed{}, disabled{}, quick{}, normal{}, slow{};
    std::optional<bool> held_fills{}, capitals{}, springy{};
    bool quiet_line = false;                                // The line only decorates, so it may be faint: hard_to_see()

    const SeedColors &colors(bool dark_one) const { return dark_one ? *dark : *light; }
};

// Every name of a seed file, as a path with a dot, for who reads others: "corners.cards", "font.name"
struct SeedColorName {
    const char *name;
    std::optional<uint32_t> SeedColors::*at;
    const char *about;
};
Constants<SeedColorName> seed_colors();
struct SeedNumberName {
    const char *name;
    std::optional<int> Seed::*at;
    int least, most;
    enum class Unit : uint8_t { Pixels, Percent, Milliseconds } unit;
};
Constants<SeedNumberName> seed_numbers();

struct SeedRead {
    Seed seed{};
    std::vector<std::string> wrong{};       // What a person has to change, a line for each. Empty: all is well
};
SeedRead read_seed(const std::string &json);
std::string to_json(const Seed &seed);      // As the file, with only what it says. Reading that gives the same again

// The skin that it stands for. With a name that stays where it is: hold the seed as long as the skin
Skin skin_of(const Seed &seed, bool dark);
std::string skin_id(const Seed &seed, bool dark);           // "mine", or "mine_dark" if it has both forms
std::string skin_name(const Seed &seed, bool dark);

// The way back: every colour and number of a skin, said. Details only where they aren't those of its shape, unless `everything`
Seed seed_of(const std::string &id, const Skin &skin, bool everything = false);

// A pair of colours that can't be read, or seen, on each other
struct HardToSee {
    bool dark = true;                       // The form
    std::string color{}, ground{};          // Their names in the seed: "muted", "card"
    uint32_t is = 0, on = 0;
    float measured = 0, needed = 0;         // WCAG's contrast
    std::optional<uint32_t> better{};       // The nearest one that would do: the same hue, lighter or darker
    bool everywhere = true;                 // `better` does on every ground that it is on, and not only on this one
    std::string words() const;              // For a person, with what to do about it
};
// Text needs 4.5 on its ground, and so does what is written on a colour. 3 need what is muted, the focus mark, and the edge of a control: the
// line, and the colours that controls are filled with. On all grounds, in both forms
std::vector<HardToSee> hard_to_see(const Seed &seed);
std::optional<uint32_t> nearest(uint32_t color, const std::vector<uint32_t> &grounds, float at_least);

// A skin that owns its name
class NamedSkin {
public:
    NamedSkin(std::string id, std::string name, const Skin &skin) : _id(std::move(id)), _name(std::move(name)), _skin(skin) {}
    const std::string &id() const { return _id; }
    Skin skin() const               // Its name is here: hold this as long as the skin is used
    {
        Skin all = _skin;
        all.name = _name.c_str();
        return all;
    }

private:
    std::string _id, _name;
    Skin _skin;
};
struct LoadedSkins {
    std::vector<NamedSkin> all{};
    std::string error{};                    // Why there is none
    explicit operator bool() const { return !all.empty(); }
    const NamedSkin *for_dark(bool dark) const;     // The one with a dark page or a light one, or else the first. nullptr without any
};
// A seed, a file as arxenal-skin writes it, or one like ../catalogue/skins.json. What is derived in it isn't read: the kit does that again
LoadedSkins load_skins(const std::string &json);
bool is_dark(const Skin &skin);

} // namespace arx
