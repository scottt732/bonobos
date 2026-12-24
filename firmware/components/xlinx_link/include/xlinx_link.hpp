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
// The same, also before there is a link
std::string own_id();
// The broker it uses, for a person to read and without a login. Empty if there is none.
std::string broker();
// In PEM, for https:// addresses of pictures, with CERTIFICATE_NAME. Empty unless the engine gave one. It stays where it is.
const std::string &certificate();
// What marks this start of the device in its input, or empty without a link
std::string boot();

} // namespace xlinx_link
