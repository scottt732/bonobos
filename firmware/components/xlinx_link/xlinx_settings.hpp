#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>

// How the device reaches the xlinx broker, kept in os_config under xlinx.*
namespace xlinx_link {

struct Settings {
    std::string uri;
    std::string username;
    std::string password;
    std::string prefix = "xlinx";
    // Of an engine that a computer has brought this device to: the only certificate to trust, and the name of its key
    std::string certificate;
    std::string key;
};

// The name in that certificate. The computer may be called anything.
inline constexpr const char *CERTIFICATE_NAME = "xlinx";

using Getter = std::function<std::optional<std::string>(const char *key)>;

// Nothing without an mqtt:// or mqtts:// address
std::optional<Settings> settings_from(const Getter &get);

// The address of a broker as a person may type it: 10.0.0.5, broker.local:1884 or mqtts://example.com. Nothing if it
// can't be one. A name and password in it aren't taken: they have their own settings.
std::optional<std::string> uri_from(const std::string &typed);

// The other way round, for a person to read: without mqtt:// and without a name and password
std::string address_of(const std::string &uri);

// True if a login saved for one address may go to the other: the same host, and encrypted if it was before
bool same_broker(const std::string &saved, const std::string &other);

// What a computer hands over with the request "xlinx", as settings to be saved together. Nothing if any of it is wrong. The
// certificate counts only for the address it came with, so a broker that somebody types later is checked as usual.
std::optional<std::map<std::string, std::string>> handed(const Getter &get);

// The only keys a computer may set through host_link
bool allowed_key(const std::string &key);

// knob- and the last two bytes of the MAC address. xlinx knows a device by this, so it stays the same.
std::string device_id_from_mac(const uint8_t mac[6]);

} // namespace xlinx_link
