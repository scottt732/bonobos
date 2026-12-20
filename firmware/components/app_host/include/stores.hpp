#pragma once

#include <string>
#include <vector>

/**
 * Whose apps this device runs. Apps are native code that can do anything, so what counts is who signed them:
 * the key of the firmware, the official store's, or that of a store the person allowed on the device.
 */
namespace stores {

struct Store {
    std::string key;            // SHA-256 of the public key, as hex
    std::string name;
    std::string repository;     // owner/name on GitHub, or empty when a computer introduced it
};

/** Reads /flash/stores.json. Call before any app is checked, with a stack in internal RAM. */
void load();

/** The key of this firmware: apps that come with BonobOS */
const std::string &own_key();
bool trusted(const std::string &key);
/** The official store first, then the ones that were allowed */
std::vector<Store> list();
/** Allow a store. One with the same key is replaced. Writes flash, as does remove(). */
bool add(const Store &store);
bool remove(const std::string &key);
/** Where an allowed store is. True if it already was there. */
bool set_repository(const std::string &key, const std::string &repository);
/** Whether the key and repository look like ones */
bool valid(const Store &store);

/** The start of a key, for a person to compare: "1A2B 3C4D 5E6F 7081" */
std::string code(const std::string &key);

} // namespace stores
