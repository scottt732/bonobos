// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/trouble.hpp
#pragma once

#include <cstdint>

namespace xlinx {

// Why there is no connection, in the words that all of xlinx uses. Never the address or the account.
struct Trouble {
    const char *key;                // Such as "login.refused"
    const char *title;
    const char *help;
};

// Lasts forever. Null for a key that isn't one.
const Trouble *find_trouble(const char *key);

// What the MQTT library tells about a connection that didn't come about, in its own numbers
struct Failure {
    int answer = 0;                 // The broker's to the sign-in, from CONNACK; 0 without one
    int error = 0;                  // esp_tls_last_esp_err
    int tls_error = 0;              // esp_tls_stack_err
    uint32_t certificate = 0;       // esp_tls_cert_verify_flags
    int socket_error = 0;           // errno
    bool own_certificate = false;   // Only one certificate counts, which the device got when it was set up
};

// Says no more than is certain: "network.unknown" rather than a guess
const char *trouble_of(const Failure &failure, bool has_login);

} // namespace xlinx
