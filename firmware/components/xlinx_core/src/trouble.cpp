// sdks/esp-idf/xlinx/xlinx_core/src/trouble.cpp
#include "xlinx/trouble.hpp"

#include <cerrno>
#include "failure_codes.hpp"

namespace xlinx {

static const char *answered(int code, bool has_login)
{
    switch (code) {
    case 1: return "broker.version";
    case 2: return "broker.client_id";
    case 3: return "broker.unavailable";
    case 4:
    case 5: return has_login ? "login.refused" : "login.needed";
    default: return "broker.closed";
    }
}

static const char *about_certificate(uint32_t flags)
{
    if (flags & codes::EXPIRED) {
        return "tls.expired";
    }
    if (flags & codes::FUTURE) {
        return "tls.not_yet_valid";
    }
    if (flags & codes::OTHER_NAME) {
        return "tls.wrong_name";
    }
    return flags & codes::NOT_TRUSTED ? "tls.unknown_issuer" : "tls.other";
}

static const char *about_network(int error)
{
    switch (error) {
    case ECONNREFUSED: return "network.refused";
    case ECONNRESET: return "network.reset";
    case ETIMEDOUT: return "network.silent";
    case ENETUNREACH:
    case EHOSTUNREACH: return "network.no_route";
    default: return "network.unknown";
    }
}

const char *trouble_of(const Failure &f, bool has_login)
{
    if (f.answer != 0) {
        return answered(f.answer, has_login);
    }
    const bool is_untrusted = f.tls_error == codes::NOT_ACCEPTED || f.tls_error == codes::NO_KNOWN_ISSUER;
    if (f.own_certificate && f.error == codes::HANDSHAKE_FAILED && is_untrusted
        && !(f.certificate & (codes::EXPIRED | codes::FUTURE))) {
        return "tls.changed";
    }
    if (f.certificate != 0) {
        return about_certificate(f.certificate);
    }
    switch (f.error) {
    case codes::NO_SUCH_NAME: return "name.unknown";
    case codes::NO_SOCKET:
    case codes::NOT_REACHED: return about_network(f.socket_error);
    case codes::TOO_LATE: return "network.silent";
    case codes::HANDSHAKE_TOO_LATE: return "tls.other";
    // What came back wasn't TLS at all, or it was and something else was wrong
    case codes::HANDSHAKE_FAILED:
        return f.tls_error == codes::NOT_TLS ? "tls.not_spoken" : f.tls_error == codes::NO_KNOWN_ISSUER ? "tls.unknown_issuer" : "tls.other";
    case codes::CLOSED: return "broker.closed";
    // Nothing went wrong with the connection: the library didn't understand the first words of the answer
    case 0: return f.socket_error == 0 ? "broker.not_mqtt" : f.socket_error == ECONNRESET ? "broker.closed" : about_network(f.socket_error);
    default: return f.socket_error == ECONNRESET ? "broker.closed" : about_network(f.socket_error);
    }
}

} // namespace xlinx
