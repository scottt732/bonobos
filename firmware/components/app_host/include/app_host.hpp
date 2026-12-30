#pragma once

#include <map>
#include <optional>
#include <string>

#include "systems/phone/esp_brookesia_phone.hpp"

/**
 * Runs the apps in /flash/apps. See sdk/bonobos.h for what they can do, and
 * docs/apps.md.
 */
namespace app_host {

/** The version of bonobos.h in this firmware */
int api();

/** Adds the installed apps to the home screen. With the LVGL lock, and a stack in internal RAM. */
void start(esp_brookesia::systems::phone::Phone &phone);

/** Why an app doesn't want its screen covered now, or null. From any task but the screen's. */
const char *busy();

/** The id and digest of each installed app. Reads flash. */
std::map<std::string, std::string> installed();

/**
 * Takes over what was received in apps/.new-<id>, if it is complete and signed. An app that is open
 * in front changes once something else is. From any task with a stack in internal RAM.
 *
 * @return  Why not, as a sentence for the person, or null
 */
const char *install(const std::string &id);

struct Installed {
    std::string name, version;
    std::string signer;         // See stores.hpp
    std::string problem;        // Why it can't be used, such as when its store was removed. Its name is its id then.
};

/** What is installed, by id. Reads flash. */
std::map<std::string, Installed> apps();

/** The id of an app on the home screen, or empty for one that is part of the firmware. With the LVGL lock. */
std::string id_of(int launcher_id);

/** Removes an app but not its settings. Says why not, or null. Needs a stack in internal RAM. */
const char *remove(const std::string &id);

/** Makes room for a new version in apps/.new-<id>, and says where that is */
std::string make_incoming(const std::string &id);

/** Who signed what was received, or empty. Only needs the file `signature`. */
std::string incoming_signer(const std::string &id);

/** Who signed what was received, when it is someone this device doesn't know yet (see stores.hpp). Or empty. */
std::string stranger(const std::string &id);

std::string sha256_hex(const std::string &data);
std::optional<std::string> read_whole_file(const std::string &path, size_t max_size);

struct SignedList {
    std::string text;           // Without its filling
    std::string signer;         // See stores.hpp. Whether to trust them is another question.
};
/** The contents of a file `signature`, if the signature is right */
std::optional<SignedList> read_signed_list(const std::string &signature);

bool valid_id(const std::string &id);

} // namespace app_host
