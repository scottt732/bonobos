#include "../net.hpp"

#include <algorithm>
#include <cstdio>

namespace arx {

namespace net {

static bool is_digit(char letter)
{
    return letter >= '0' && letter <= '9';
}

static int hex_value(char letter)
{
    return is_digit(letter) ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : letter >= 'A' && letter <= 'F' ? letter - 'A' + 10 : -1;
}

std::string hex_text(unsigned value, int digits)
{
    char text[12];
    snprintf(text, sizeof(text), "%0*x", digits, value);
    return text;
}

bool parse_number(const std::string &text, int max, int &to)
{
    if (text.empty() || text.size() > 5 || (text.size() > 1 && text[0] == '0')) {
        return false;
    }
    int value = 0;
    for (const char letter : text) {
        if (!is_digit(letter)) {
            return false;
        }
        value = value * 10 + (letter - '0');
    }
    if (value > max) {
        return false;
    }
    to = value;
    return true;
}

static std::vector<std::string> split(const std::string &text, char at)
{
    std::vector<std::string> parts(1);
    for (const char letter : text) {
        if (letter == at) {
            parts.emplace_back();
        } else {
            parts.back() += letter;
        }
    }
    return parts;
}

bool parse_v4(const std::string &text, uint32_t &to)
{
    const std::vector<std::string> parts = split(text, '.');
    if (parts.size() != 4) {
        return false;
    }
    uint32_t address = 0;
    for (const std::string &part : parts) {
        int value = 0;
        if (!parse_number(part, 255, value)) {
            return false;
        }
        address = address << 8 | static_cast<uint32_t>(value);
    }
    to = address;
    return true;
}

std::string v4_text(uint32_t address)
{
    std::string text;
    for (int shift = 24; shift >= 0; shift -= 8) {
        text += std::to_string(address >> shift & 255);
        text += shift ? "." : "";
    }
    return text;
}

uint32_t mask_of(int prefix)
{
    return prefix <= 0 ? 0 : prefix >= 32 ? 0xFFFFFFFF : 0xFFFFFFFF << (32 - prefix);
}

int prefix_of(uint32_t mask)
{
    for (int prefix = 0; prefix <= 32; prefix++) {
        if (mask_of(prefix) == mask) {
            return prefix;
        }
    }
    return -1;
}

bool is_private(uint32_t address)
{
    return address >> 24 == 10 || address >> 20 == (172 << 4 | 1) || address >> 16 == (192 << 8 | 168);
}

bool is_host(uint32_t address, int prefix)
{
    if (address >> 24 == 0 || address >> 24 >= 224) {
        return false;
    }
    if (prefix < 0 || prefix > 30) {
        return true;
    }
    const uint32_t own = address & ~mask_of(prefix);
    return own != 0 && own != ~mask_of(prefix);
}

// Groups between colons, the last one perhaps an IPv4 address. Nothing at all is fine: it stands beside "::".
static bool parse_groups(const std::string &text, bool last, std::vector<uint16_t> &to)
{
    if (text.empty()) {
        return true;
    }
    const std::vector<std::string> parts = split(text, ':');
    for (size_t i = 0; i < parts.size(); i++) {
        const std::string &part = parts[i];
        uint32_t tail = 0;
        if (last && i + 1 == parts.size() && parse_v4(part, tail)) {
            to.push_back(static_cast<uint16_t>(tail >> 16));
            to.push_back(static_cast<uint16_t>(tail));
            break;
        }
        if (part.empty() || part.size() > 4) {
            return false;
        }
        unsigned value = 0;
        for (const char letter : part) {
            if (hex_value(letter) < 0) {
                return false;
            }
            value = value << 4 | static_cast<unsigned>(hex_value(letter));
        }
        to.push_back(static_cast<uint16_t>(value));
    }
    return true;
}

bool parse_v6(const std::string &text, V6 &to)
{
    if (text.size() > 45) {
        return false;
    }
    std::vector<uint16_t> before, after;
    const size_t gap = text.find("::");
    if (gap == std::string::npos) {
        if (!parse_groups(text, true, before) || before.size() != 8) {
            return false;
        }
    } else if (!parse_groups(text.substr(0, gap), false, before) || !parse_groups(text.substr(gap + 2), true, after) || before.size() + after.size() > 7) {
        return false;           // A second "::" leaves an empty group in what comes after the first
    }
    V6 address;
    for (size_t i = 0; i < before.size(); i++) {
        address.groups[i] = before[i];
    }
    for (size_t i = 0; i < after.size(); i++) {
        address.groups[8 - after.size() + i] = after[i];
    }
    to = address;
    return true;
}

std::vector<V6Piece> v6_pieces(const V6 &address)
{
    const auto &groups = address.groups;
    const bool mapped = groups[0] == 0 && groups[1] == 0 && groups[2] == 0 && groups[3] == 0 && groups[4] == 0 && groups[5] == 0xFFFF;
    int start = -1, length = 1;         // Of the longest run of zeros, the first of equal ones. One alone is written.
    for (int i = 0; i < 8; i++) {
        int run = 0;
        while (i + run < 8 && groups[static_cast<size_t>(i + run)] == 0) {
            run++;
        }
        if (run > length) {
            start = i;
            length = run;
        }
        i += run;
    }
    std::vector<V6Piece> pieces;
    for (int i = 0; i < 8; i++) {
        if (i == start) {
            pieces.push_back({"::", start, length});
            i += length - 1;
            continue;
        }
        const unsigned group = groups[static_cast<size_t>(i)];
        const bool dotted = mapped && i >= 6;           // An IPv4 address, written as one
        if (i > 0 && i != start + length) {
            pieces.push_back({dotted && i == 7 ? "." : ":", i, 0});
        }
        pieces.push_back({dotted ? std::to_string(group >> 8) + "." + std::to_string(group & 255) : hex_text(group, 1), i, 1});
    }
    return pieces;
}

std::string v6_text(const V6 &address)
{
    std::string text;
    for (const V6Piece &piece : v6_pieces(address)) {
        text += piece.text;
    }
    return text;
}

bool parse_prefix(const std::string &text, Family family, int &to)
{
    return parse_number(!text.empty() && text[0] == '/' ? text.substr(1) : text, family == Family::V6 ? 128 : 32, to);
}

bool parse_cidr(const std::string &text, Cidr &to)
{
    const size_t slash = text.find('/');
    if (slash == std::string::npos) {
        return false;
    }
    Cidr cidr;
    const std::string address = text.substr(0, slash);
    if (parse_v6(address, cidr.v6)) {
        cidr.family = Family::V6;
    } else if (!parse_v4(address, cidr.v4)) {
        return false;
    }
    if (!parse_number(text.substr(slash + 1), cidr.family == Family::V6 ? 128 : 32, cidr.prefix)) {
        return false;
    }
    to = cidr;
    return true;
}

static std::string address_text(const Cidr &cidr)
{
    return cidr.family == Family::V6 ? v6_text(cidr.v6) : v4_text(cidr.v4);
}

std::string cidr_text(const Cidr &cidr)
{
    return address_text(cidr) + "/" + std::to_string(cidr.prefix);
}

// The first or the last address of the network
static Cidr end_of(const Cidr &cidr, bool last)
{
    Cidr end = cidr;
    end.v4 = (cidr.v4 & mask_of(cidr.prefix)) | (last ? ~mask_of(cidr.prefix) : 0);
    for (int i = 0; i < 8; i++) {
        const int own = std::clamp(cidr.prefix - i * 16, 0, 16);          // Bits of this group that name the network
        const unsigned rest = 0xFFFFu >> own;
        uint16_t &group = end.v6.groups[static_cast<size_t>(i)];
        group = static_cast<uint16_t>((group & ~rest) | (last ? rest : 0));
    }
    return end;
}

std::string network_text(const Cidr &cidr)
{
    return address_text(end_of(cidr, false));
}

// In IPv4 the first address names the network and the last one is for all in it, unless there are only one or two. In
// IPv6 the first one is for the routers there (RFC 4291), and the last one is like any other.
std::string first_host_text(const Cidr &cidr)
{
    Cidr first = end_of(cidr, false);
    if (cidr.family == Family::V6 && cidr.prefix < 127) {
        first.v6.groups[7] |= 1;
    } else if (cidr.family == Family::V4 && cidr.prefix < 31) {
        first.v4 |= 1;
    }
    return address_text(first);
}

std::string last_host_text(const Cidr &cidr)
{
    Cidr last = end_of(cidr, true);
    if (cidr.family == Family::V4 && cidr.prefix < 31) {
        last.v4--;
    }
    return address_text(last);
}

std::string broadcast_text(const Cidr &cidr)
{
    return cidr.family == Family::V6 || cidr.prefix > 30 ? std::string() : address_text(end_of(cidr, true));
}

std::string host_count_text(const Cidr &cidr)
{
    if (cidr.family == Family::V6) {
        return "2^" + std::to_string(128 - cidr.prefix);
    }
    const uint32_t others = ~mask_of(cidr.prefix);          // One less than there are addresses, which may be 2^32
    return std::to_string(cidr.prefix > 30 ? others + 1 : others - 1);
}

bool parse_port(const std::string &text, bool allow_zero, int &to)
{
    int port = 0;
    if (!parse_number(text, 65535, port) || (port == 0 && !allow_zero)) {
        return false;
    }
    to = port;
    return true;
}

const char *port_name(int port)
{
    static const struct {
        uint16_t port;
        const char *name;
    } known[] = {
        {21, "FTP"}, {22, "SSH"}, {23, "Telnet"}, {25, "SMTP"}, {53, "DNS"}, {67, "DHCP"}, {69, "TFTP"}, {80, "HTTP"}, {123, "NTP"}, {161, "SNMP"},
        {443, "HTTPS"}, {445, "SMB"}, {514, "Syslog"}, {554, "RTSP"}, {631, "IPP"}, {853, "DNS over TLS"}, {1883, "MQTT"}, {1900, "SSDP"}, {3389, "RDP"},
        {5353, "mDNS"}, {5683, "CoAP"}, {5900, "VNC"}, {8123, "Home Assistant"}, {8883, "MQTT over TLS"}, {9100, "Printer"},
    };
    for (const auto &one : known) {
        if (one.port == port) {
            return one.name;
        }
    }
    return nullptr;
}

bool parse_mac(const std::string &text, Mac &to)
{
    const bool bare = text.size() == 12;
    if (!bare && (text.size() != 17 || (text[2] != ':' && text[2] != '-'))) {
        return false;
    }
    Mac mac{};
    for (size_t i = 0; i < 6; i++) {
        const size_t at = i * (bare ? 2 : 3);
        const int high = hex_value(text[at]), low = hex_value(text[at + 1]);
        if (high < 0 || low < 0 || (!bare && i < 5 && text[at + 2] != text[2])) {
            return false;
        }
        mac[i] = static_cast<uint8_t>(high << 4 | low);
    }
    to = mac;
    return true;
}

std::string mac_text(const Mac &mac, char separator)
{
    std::string text;
    for (const uint8_t byte : mac) {
        if (separator && !text.empty()) {
            text += separator;
        }
        text += hex_text(byte, 2);
    }
    return text;
}

HostKind host_kind(const std::string &text)
{
    uint32_t v4 = 0;
    V6 v6;
    if (parse_v4(text, v4)) {
        return HostKind::V4;
    }
    if (parse_v6(text, v6)) {
        return HostKind::V6;
    }
    if (text.empty() || text.size() > 253) {
        return HostKind::None;
    }
    bool number = false;
    for (const std::string &label : split(text, '.')) {
        if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') {
            return HostKind::None;
        }
        number = true;
        for (const char letter : label) {
            const bool alpha = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z');
            if (!alpha && !is_digit(letter) && letter != '-') {
                return HostKind::None;
            }
            number = number && is_digit(letter);
        }
    }
    return number ? HostKind::None : HostKind::Name;
}

float signal_share(int dbm)
{
    return std::clamp(static_cast<float>(dbm + 90) / 60, 0.0f, 1.0f);
}

int signal_bars(float share)
{
    return share > 0 ? std::min(4, 1 + static_cast<int>(share * 4)) : 0;
}

} // namespace net

} // namespace arx
