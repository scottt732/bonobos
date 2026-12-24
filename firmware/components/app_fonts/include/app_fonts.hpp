#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "card_files.hpp"
#include "lvgl.h"

/**
 * The device's text fonts: the built-in ones, or a .ttf or .otf from the app flash or the card's
 * `fonts` folder.
 * Characters a chosen font lacks, such as icons, come from the built-in ones.
 */
namespace app_fonts {

/** Text in `size` pixels. The built-in sizes are the even ones from 8 to 44. LVGL task only. */
const lv_font_t *get(int size);

/** The same, whatever font is chosen. */
const lv_font_t *built_in(int size);

/** 20 px, for names and messages that may be Chinese or have accents. */
const lv_font_t *text();

/** Pictures instead of letters: write them with xlinx::icon_text(). The built-in font if there is no memory for it. */
const lv_font_t *icons(int size);

/** A font file, in any size. Use and destroy with LVGL locked, after everything that shows it. */
class Typeface {
public:
    /** Null when the file is not a usable font. */
    static std::shared_ptr<Typeface> create(card_files::Bytes bytes);
    ~Typeface();
    Typeface(const Typeface &) = delete;
    Typeface &operator=(const Typeface &) = delete;

    /** Null when there is no memory for it. */
    const lv_font_t *get(int size, const lv_font_t *fallback);

private:
    Typeface() = default;

    card_files::Bytes _bytes;
    std::map<int, lv_font_t *> _sizes;
};

/**
 * Loads the fonts. Call once, with LVGL running and before any screen is made. If the device
 * crashed while starting with the chosen font, it goes back to the built-in one.
 */
void start();

/** Path of the chosen font, or empty for the built-in one. */
std::string chosen();

/** Takes effect at the next start. */
bool choose(const std::string &path);

/** Both call back from another task, with LVGL locked. */
void list(std::function<void(std::vector<std::string>)> done);
void load(const std::string &path, std::function<void(std::shared_ptr<Typeface>)> done);

} // namespace app_fonts
