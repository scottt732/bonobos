#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "lvgl.h"

/**
 * The home screen's picture, from the card's `pictures` folder. Until one is chosen, it is
 * wallpaper.jpg, .jpeg or .png at the top of the card. Call everything with LVGL locked;
 * callbacks come from another task, also with LVGL locked.
 */
namespace wallpaper {

constexpr int SIZE = 466;

using Pixels = std::shared_ptr<uint16_t>;      // SIZE x SIZE in RGB565

/** Shows it behind `screen` once read, and again each time the card comes back. */
void start(lv_obj_t *screen);

/** Path of the chosen picture, or empty for none. */
std::string current();

void list(std::function<void(std::vector<std::string>)> done);

/** Gives null when the picture can't be shown. */
void load(const std::string &path, std::function<void(Pixels)> done);

/** Shows and remembers it. An empty path and null pixels mean black. */
void use(const std::string &path, Pixels pixels);

void describe(lv_image_dsc_t &image, const Pixels &pixels);

} // namespace wallpaper
