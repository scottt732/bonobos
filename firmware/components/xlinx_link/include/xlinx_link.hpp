#pragma once

#include <string>
#include "esp_err.h"

// The device's link to xlinx, which lets the dial and the screen control websites and other apps. The connection
// stays up whichever app is open. Without settings nothing is started.
namespace xlinx_link {

// Call once, after os_config::load() and Wi-Fi setup. ESP_ERR_NOT_FOUND until `tools/bonobos.py xlinx` set it up.
esp_err_t start();
// Such as knob-3f2a, or empty without a link
std::string device_id();
// What marks this start of the device in its input, or empty without a link
std::string boot();

} // namespace xlinx_link
