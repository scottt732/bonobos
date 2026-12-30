#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

/**
 * The end of the log, in memory that a restart leaves as it is. A device that hangs can't say why, and what it logged
 * before is gone with the restart. The next start reads it here.
 *
 * What lies there after the power was off is anything at all, so nothing in it is trusted. No constructor, for the same reason.
 */
struct LastWords {
    static constexpr uint32_t SIZE = 8 * 1024;

    /** What was logged before this start, from the first whole line on. Empty if nothing is there */
    std::string read() const;
    /** From now on it keeps what this start logs */
    void clear();
    void add(char c);

    uint32_t mark;
    uint32_t end;           // Characters written
    uint32_t end_inverted;  // To tell a count from what happens to lie there
    char ring[SIZE];
};
