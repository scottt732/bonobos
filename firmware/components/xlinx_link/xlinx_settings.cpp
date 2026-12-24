#include "xlinx_settings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace xlinx_link {

static constexpr const char *KEYS[] = {"xlinx.uri", "xlinx.username", "xlinx.password", "xlinx.prefix"};
static constexpr const char *TRUST = "xlinx.trust", *KEY = "xlinx.key", *TRUSTED_AT = "xlinx.trusted_at";
static constexpr size_t MAX_CERTIFICATE = 4096, MAX_TEXT = 256;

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
    if (get(TRUSTED_AT).value_or("") == s.uri) {
        s.certificate = get(TRUST).value_or("");
        s.key = get(KEY).value_or("");
    }
    return s;
}

static constexpr const char *PLAIN = "mqtt://", *SECURE = "mqtts://";

static bool starts(const std::string &text, const char *with)
{
    return text.rfind(with, 0) == 0;
}

std::optional<std::string> uri_from(const std::string &typed)
{
    const size_t first = typed.find_first_not_of(' ');
    if (first == std::string::npos) {
        return std::nullopt;
    }
    std::string rest = typed.substr(first, typed.find_last_not_of(' ') - first + 1);
    std::string scheme = PLAIN;
    for (const char *one : {PLAIN, SECURE}) {
        if (starts(rest, one)) {
            scheme = one;
            rest.erase(0, scheme.size());
        }
    }
    const size_t colon = rest.find(':');
    const std::string host = rest.substr(0, colon);
    const bool fine = !host.empty() && host.front() != '.' && host.front() != '-' &&
                      std::all_of(host.begin(), host.end(), [](unsigned char c) {
                          return std::isalnum(c) || c == '.' || c == '-' || c == '_';
                      });
    if (!fine) {
        return std::nullopt;
    }
    if (colon != std::string::npos) {
        const std::string port = rest.substr(colon + 1);
        if (port.empty() || port.size() > 5 || !std::all_of(port.begin(), port.end(), [](unsigned char c) { return std::isdigit(c); })) {
            return std::nullopt;
        }
        const int number = std::stoi(port);
        if (number < 1 || number > 65535) {
            return std::nullopt;
        }
    }
    return scheme + rest;
}

std::string address_of(const std::string &uri)
{
    const bool secure = starts(uri, SECURE);
    std::string rest = secure ? uri.substr(std::string(SECURE).size()) : starts(uri, PLAIN) ? uri.substr(std::string(PLAIN).size()) : uri;
    const size_t login = rest.rfind('@');
    if (login != std::string::npos) {
        rest.erase(0, login + 1);
    }
    return (secure ? SECURE : "") + rest;
}

static std::string host_of(const std::string &uri)
{
    std::string rest = address_of(uri);
    if (starts(rest, SECURE)) {
        rest.erase(0, std::string(SECURE).size());
    }
    // An address of IPv6 is in brackets, and has colons of its own
    size_t from = !rest.empty() && rest[0] == '[' ? std::min(rest.find(']'), rest.size()) : 0;
    rest.erase(std::min(rest.find(':', from), rest.size()));
    std::transform(rest.begin(), rest.end(), rest.begin(), [](unsigned char c) { return std::tolower(c); });
    return rest;
}

bool same_broker(const std::string &saved, const std::string &other)
{
    return host_of(saved) == host_of(other) && (starts(other, SECURE) || !starts(saved, SECURE));
}

std::optional<std::map<std::string, std::string>> handed(const Getter &get)
{
    const auto text = [&](const char *key) { return get(key).value_or(""); };
    const std::string uri = text("uri"), username = text("username"), password = text("password"), prefix = text("prefix"),
                      trust = text("trust"), key = text("key");
    for (const std::string *one : {&uri, &username, &password, &prefix, &key}) {
        if (one->empty() || one->size() > MAX_TEXT) {
            return std::nullopt;
        }
    }
    const bool is_certificate = starts(trust, "-----BEGIN CERTIFICATE-----") && trust.size() <= MAX_CERTIFICATE;
    const bool is_key = std::all_of(key.begin(), key.end(), [](unsigned char c) { return std::isxdigit(c); });
    if (!starts(uri, SECURE) || uri_from(uri) != uri || !is_certificate || !is_key) {
        return std::nullopt;
    }
    return std::map<std::string, std::string>{{KEYS[0], uri}, {KEYS[1], username}, {KEYS[2], password}, {KEYS[3], prefix},
                                              {TRUST, trust}, {KEY, key}, {TRUSTED_AT, uri}};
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
