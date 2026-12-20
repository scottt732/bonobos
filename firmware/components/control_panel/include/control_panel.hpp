#pragma once

#include "lvgl.h"

// Wi-Fi, Bluetooth, the wake word, volume and brightness, pulled down from the top edge. Over an app that
// has a menu of its own, that comes first, with a way on to these.
// All of it with the LVGL lock held.
namespace control_panel {

// Call before voice::create_ui(), so that its screen is above the panel. `busy` says why an app must not
// be covered now, or null.
void start(const char *(*busy)());
// For screens where a tap anywhere must reach the app. Closes the panel too.
void set_hidden(bool hidden);

// Also while it moves
bool is_shown();

struct Menu {
    void (*fill)(lv_obj_t *page) = nullptr;     // Each time it is pulled down. Null for no menu.
    void (*turn)(int steps) = nullptr;          // The dial, while the menu shows. May be null.
};
// For the app in front. What the last one filled in is gone when this returns.
void set_menu(const Menu &menu);
// Slides the app's menu away, if it shows
void close_menu();

} // namespace control_panel
