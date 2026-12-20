#pragma once

#include "systems/phone/esp_brookesia_phone.hpp"

/** The order of the apps on the home screen, and removing them there */
namespace home_screen {

/** Once every app is on it. With the LVGL lock. */
void start(esp_brookesia::systems::phone::Phone &phone);

} // namespace home_screen
