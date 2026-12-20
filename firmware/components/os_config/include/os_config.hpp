#pragma once

#include <optional>
#include <string>

/**
 * The device's own choices, such as the wallpaper and font, in /flash/config.json. Wi-Fi and
 * Bluetooth keep theirs in NVS, which the system manages.
 */
namespace os_config {

/** Call after flash_files::init(). Without the file, every choice is unset. */
void load();

std::optional<std::string> get(const char *key);

/** Saves at once. The calling task's stack must be in internal RAM, as for any flash write. */
bool set(const char *key, const std::string &value);

} // namespace os_config
