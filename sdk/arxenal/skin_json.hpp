#pragma once

#include <string>
#include <vector>
#include "theme.hpp"

// A skin as data, with every colour that the kit makes of its own ones: what ../catalogue/skins.json has, for the kit on other platforms.
// Nothing else in the kit needs this. The way back is load_skins() in seed.hpp.
namespace arx {

constexpr int SKINS_VERSION = 13;        // Of the format: `v`

std::string to_json(const std::string &id, const Skin &skin);       // One of them, without lines
std::string skins_file(const std::string &generated_by, const std::vector<std::string> &skins);     // Of what to_json() gives

std::string colour_text(uint32_t rgb);  // "#3D9BFF", as in that file
const char *name_of(Surface one);
const char *name_of(Track one);
const char *name_of(Thumb one);
const char *name_of(FocusMark one);

} // namespace arx
