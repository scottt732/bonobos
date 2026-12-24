// sdks/esp-idf/xlinx/xlinx_core/src/failure_codes.hpp
#pragma once

#include <cstdint>

// ESP-IDF's and Mbed TLS's numbers, here as well so that the tests need neither. link.cpp compares them.
namespace xlinx::codes {

constexpr int NO_SUCH_NAME = 0x8001;
constexpr int NO_SOCKET = 0x8002;
constexpr int NOT_REACHED = 0x8004;
constexpr int TOO_LATE = 0x8006;
constexpr int CLOSED = 0x8008;
constexpr int HANDSHAKE_TOO_LATE = 0x8009;
constexpr int HANDSHAKE_FAILED = 0x801A;

constexpr int NOT_TLS = 0x7200;
constexpr int NOT_ACCEPTED = 0x2700;
constexpr int NO_KNOWN_ISSUER = 0x3000;      // ESP-IDF's bundle gives up with this, and then has no flags

constexpr uint32_t EXPIRED = 0x01;
constexpr uint32_t OTHER_NAME = 0x04;
constexpr uint32_t NOT_TRUSTED = 0x08;
constexpr uint32_t FUTURE = 0x0200;

} // namespace xlinx::codes
