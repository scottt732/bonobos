#pragma once

#include <cstdint>
#include <string>

/** Keeps the last part of the log, so that a computer can read it without the cable */
namespace log_keeper {

void start();

/** Keeps the log off the serial port while a computer uses that for something else */
void set_serial(bool on);

/**
 * The log from a position on, in whole or in part. Moves `from` to where the next part starts. A
 * position that is no longer kept becomes the oldest one that is.
 */
std::string read(uint32_t &from, size_t max_size);

} // namespace log_keeper
