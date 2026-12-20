#pragma once

#include <optional>
#include <string>
#include <vector>

// Who may connect over Wi-Fi, and proving it
namespace host_link::keys {

std::string random(size_t size);
std::string hmac(const std::string &key, const std::string &message);

std::string to_hex(const std::string &bytes);
std::string from_hex(const std::string &hex);

/** Makes a key with the owner of `theirs`. Returns the key and sets `ours`, or returns nothing. */
std::optional<std::string> agree(const std::string &theirs, std::string &ours);

/** The calling task's stack must be in internal RAM */
std::optional<std::string> find(const std::string &id);
bool add(const std::string &id, const std::string &name, const std::string &key);
std::vector<std::string> names();
void forget_all();

} // namespace host_link::keys
