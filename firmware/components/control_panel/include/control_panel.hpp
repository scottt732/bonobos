#pragma once

// Wi-Fi, Bluetooth, the microphone and Assist, pulled down from the top edge over any app.
// All of it with the LVGL lock held.
namespace control_panel {

// Call before voice::create_ui(), so that its screen is above the panel. `busy` says why an app must not
// be covered now, or null.
void start(const char *(*busy)());
// For screens where a tap anywhere must reach the app. Closes the panel too.
void set_hidden(bool hidden);

} // namespace control_panel
