// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/route_watch.hpp
#pragma once

#include <cstdint>

namespace xlinx {

// A connection stays on the network that it was opened on, also when the device gets a better one, such as a cable. This says when to
// open it again. Networks are told apart by their address only.
class RouteWatch {
public:
    static constexpr uint32_t SETTLE_MS = 2'000;    // A cable that is only lent for a moment, or half plugged in, doesn't count

    // `used`: what the connection was opened on, or null without one. `best`: what a new one would use, or null
    bool should_move(const void *used, const void *best, uint32_t now_ms)
    {
        if (!used || !best || used == best) {
            _seen = nullptr;
            return false;
        }
        if (best != _seen) {
            _seen = best;
            _since = now_ms;
            return false;
        }
        if (now_ms - _since < SETTLE_MS) {
            return false;
        }
        _since = now_ms;                            // Not again at once: it takes a moment
        return true;
    }

private:
    const void *_seen = nullptr;
    uint32_t _since = 0;
};

} // namespace xlinx
