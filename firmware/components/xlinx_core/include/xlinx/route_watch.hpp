// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/route_watch.hpp
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace xlinx {

// A connection stays on the network that it was opened on, also when the device gets a better one, such as a cable. This says when to
// try the broker over that. Networks are told apart by their address only.
class RouteWatch {
public:
    static constexpr uint32_t SETTLE_MS = 2'000;    // A cable that is only lent for a moment, or half plugged in, doesn't count
    static constexpr uint32_t AGAIN_MS = 15'000;    // The broker may be out of reach that way

    // `used`: what the connection was opened on, or null without one. `best`: what a new one would use, or null
    bool should_try(const void *used, const void *best, uint32_t now_ms)
    {
        if (!used || !best || used == best) {
            _seen = nullptr;
            return false;
        }
        if (best != _seen) {
            _seen = best;
            _since = now_ms;
            _wait = SETTLE_MS;
            return false;
        }
        if (now_ms - _since < _wait) {
            return false;
        }
        _since = now_ms;
        _wait = AGAIN_MS;
        return true;
    }

private:
    const void *_seen = nullptr;
    uint32_t _since = 0, _wait = SETTLE_MS;
};

struct Place {
    std::string host;
    int port;
};

// Where the broker of an address such as mqtts://broker.example is. Nothing for what isn't one
inline std::optional<Place> place_of(const std::string &uri)
{
    const size_t start = uri.find("://");
    if (start == std::string::npos) {
        return std::nullopt;
    }
    const std::string scheme = uri.substr(0, start);
    int port = scheme == "mqtt" ? 1883 : scheme == "mqtts" ? 8883 : scheme == "ws" ? 80 : scheme == "wss" ? 443 : 0;
    std::string host = uri.substr(start + 3, uri.find('/', start + 3) - (start + 3));
    host.erase(0, host.rfind('@') + 1);             // A login. Without one, rfind + 1 is 0
    const size_t end = host.find(']'), colon = host.find(':', end == std::string::npos ? 0 : end);
    if (colon != std::string::npos) {
        port = 0;
        for (const char c : host.substr(colon + 1)) {
            if (c < '0' || c > '9' || port > 65535) {
                return std::nullopt;
            }
            port = port * 10 + (c - '0');
        }
        host.resize(colon);
    }
    if (end != std::string::npos && host.front() == '[' && host.back() == ']') {
        host = host.substr(1, host.size() - 2);
    }
    if (host.empty() || port < 1 || port > 65535) {
        return std::nullopt;
    }
    return Place{host, port};
}

} // namespace xlinx
