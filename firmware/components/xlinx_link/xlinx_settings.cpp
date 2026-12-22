#include "xlinx_settings.hpp"

#include <cstdio>

namespace xlinx_link {

static constexpr const char *KEYS[] = {"xlinx.uri", "xlinx.username", "xlinx.password", "xlinx.prefix"};

std::optional<Settings> settings_from(const Getter &get)
{
    Settings s;
    s.uri = get(KEYS[0]).value_or("");
    if (s.uri.rfind("mqtt://", 0) != 0 && s.uri.rfind("mqtts://", 0) != 0) {
        return std::nullopt;
    }
    s.username = get(KEYS[1]).value_or("");
    s.password = get(KEYS[2]).value_or("");
    const std::string prefix = get(KEYS[3]).value_or("");
    if (!prefix.empty()) {
        s.prefix = prefix;
    }
    return s;
}

bool allowed_key(const std::string &key)
{
    for (const char *allowed : KEYS) {
        if (key == allowed) {
            return true;
        }
    }
    return false;
}

std::string device_id_from_mac(const uint8_t mac[6])
{
    char id[16];
    std::snprintf(id, sizeof id, "knob-%02x%02x", mac[4], mac[5]);
    return id;
}

} // namespace xlinx_link
