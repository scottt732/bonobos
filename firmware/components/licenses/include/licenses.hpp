#pragma once

#include <functional>
#include <string>
#include <vector>

/**
 * The license texts on the app flash and the memory card, found by where they are:
 *
 *   licenses/<type>/<name>.txt               for the device itself
 *   apps/<app>/licenses/<type>/<name>.txt    for what an app brings
 *
 * The type is any folder name, such as fonts, images, sounds or software.
 */
namespace licenses {

struct Entry {
    std::string type;       // "Fonts"
    std::string name;       // "Pacifico"
    std::string terms;      // "Open Font License", or empty when not recognized
    std::string app;        // Empty for the device itself
    std::string path;
    bool on_card = false;
};

/** Both call back from another task, with LVGL locked. Entries come in order of type, then name. */
void find(std::function<void(std::vector<Entry>)> done);
void read(const Entry &entry, std::function<void(std::string)> done);

} // namespace licenses
