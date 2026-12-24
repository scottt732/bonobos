// sdks/esp-idf/xlinx/xlinx_core/test/test_trouble.cpp
#include <cerrno>
#include <cstdio>
#include <string>
#include "../src/failure_codes.hpp"
#include "xlinx/trouble.hpp"

static int failures = 0;

using namespace xlinx;

static void expect(const char *key, const Failure &failure, bool has_login = true)
{
    const char *got = trouble_of(failure, has_login);
    if (std::string(got) != key || !find_trouble(got)) {
        std::fprintf(stderr, "expected %s, got %s\n", key, got);
        ++failures;
    }
}

static Failure network(int error, int socket_error = 0)
{
    Failure f;
    f.error = error;
    f.socket_error = socket_error;
    return f;
}

static Failure tls(int tls_error, uint32_t certificate = 0)
{
    Failure f;
    f.error = codes::HANDSHAKE_FAILED;
    f.tls_error = tls_error;
    f.certificate = certificate;
    return f;
}

static Failure answer(int code)
{
    Failure f;
    f.answer = code;
    return f;
}

int main()
{
    expect("login.refused", answer(4));
    expect("login.refused", answer(5));
    expect("login.needed", answer(5), false);
    expect("broker.unavailable", answer(3));
    expect("broker.closed", answer(200));
    expect("name.unknown", network(codes::NO_SUCH_NAME));
    expect("network.refused", network(codes::NOT_REACHED, ECONNREFUSED));
    expect("network.no_route", network(codes::NOT_REACHED, EHOSTUNREACH));
    expect("network.unknown", network(codes::NOT_REACHED));
    expect("network.silent", network(codes::TOO_LATE));
    expect("broker.closed", network(codes::CLOSED));
    expect("broker.closed", network(0, ECONNRESET));
    expect("broker.not_mqtt", {});
    expect("network.unknown", network(0, EIO));
    expect("network.unknown", network(0x8003));
    expect("tls.not_spoken", tls(codes::NOT_TLS));
    expect("tls.other", tls(0x7280));
    expect("tls.unknown_issuer", tls(0x2700, codes::NOT_TRUSTED));
    expect("tls.unknown_issuer", tls(codes::NO_KNOWN_ISSUER));
    expect("tls.wrong_name", tls(0x2700, codes::NOT_TRUSTED | codes::OTHER_NAME));
    Failure impostor = tls(codes::NOT_ACCEPTED);        // As seen on a device, without flags
    impostor.own_certificate = true;
    expect("tls.changed", impostor);
    impostor.certificate = codes::NOT_TRUSTED;
    expect("tls.changed", impostor);
    impostor.certificate = codes::EXPIRED;
    expect("tls.expired", impostor);
    impostor = tls(codes::NOT_TLS);
    impostor.own_certificate = true;
    expect("tls.not_spoken", impostor);
    if (find_trouble("nothing") || find_trouble(nullptr)) {
        ++failures;
    }
    if (failures) {
        return 1;
    }
    std::puts("trouble: ok");
    return 0;
}
