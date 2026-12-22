#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "frames.hpp"

struct cJSON;

namespace host_link {

class Connection {
public:
    virtual ~Connection() = default;
    /** Waits a moment. Returns how much came, 0 if nothing did, or -1 when the computer is gone. */
    virtual int read(char *buffer, size_t size) = 0;
    virtual void write(const std::string &data) = 0;
    /** A computer started or stopped using it */
    virtual void in_use(bool) {}
    virtual bool is_cable() const = 0;
    /** How much the computer may send ahead of what has been taken in */
    virtual size_t window() const = 0;
    /** How much to take in before saying so. Small packets in between slow Wi-Fi to a crawl. */
    virtual size_t acknowledge_every() const = 0;
    /** How long without a word means that the computer is gone */
    virtual int patience_s() const = 0;
};

struct Shared {
    std::function<const char *()> busy;
    std::function<void()> before_change;
    std::function<bool()> pairing;
};

/** Serves one connection until the computer is gone. A cable never is, so that one never returns. */
void serve(Connection &connection, const Shared &shared);

} // namespace host_link
