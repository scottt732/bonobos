#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// How the device reaches the xlinx broker, kept in os_config under xlinx.*
namespace xlinx_link {

struct Settings {
    std::string uri;
    std::string username;
    std::string password;
    std::string prefix = "xlinx";
};

using Getter = std::function<std::optional<std::string>(const char *key)>;

// Nothing without an mqtt:// or mqtts:// address
std::optional<Settings> settings_from(const Getter &get);

// The only keys a computer may set through host_link
bool allowed_key(const std::string &key);

// knob- and the last two bytes of the MAC address. xlinx knows a device by this, so it stays the same.
std::string device_id_from_mac(const uint8_t mac[6]);

} // namespace xlinx_link
