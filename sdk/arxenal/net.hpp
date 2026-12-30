#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Addresses and networks as numbers and text
namespace arx {

// What is valid, and what follows from it. This needs only the standard library, not LVGL or the rest of the kit. A parser
// returns false for what isn't valid, and then leaves `to` as it was. None of them takes spaces.
namespace net {

enum class Family : uint8_t { V4, V6 };

// IPv4: four numbers without zeros before them, as some programs read 010 as 8. The first part is the highest byte.
bool parse_v4(const std::string &text, uint32_t &to);
std::string v4_text(uint32_t address);
uint32_t mask_of(int prefix);                   // 24 is 255.255.255.0
int prefix_of(uint32_t mask);                   // -1 for a mask with a hole
bool is_private(uint32_t address);              // 10/8, 172.16/12 or 192.168/16
// Whether one device can have it: not 0.x.x.x, nor from 224.0.0.0 on. With a prefix up to 30 also not the first
// address of its network, which names the network, nor the last one, which is for all in it.
bool is_host(uint32_t address, int prefix = -1);

struct V6 {
    std::array<uint16_t, 8> groups{};
    bool operator==(const V6 &other) const { return groups == other.groups; }
    bool operator!=(const V6 &other) const { return groups != other.groups; }
};
// A part of how one is written: the groups that it stands for, or a separator (count 0)
struct V6Piece {
    std::string text;
    int first, count;
};
bool parse_v6(const std::string &text, V6 &to);         // Any way of writing one, without a zone or brackets
std::vector<V6Piece> v6_pieces(const V6 &address);      // As RFC 5952 says
std::string v6_text(const V6 &address);

// Digits without a zero before them, up to `max`
bool parse_number(const std::string &text, int max, int &to);
std::string hex_text(unsigned value, int digits);       // At least so many

// "/24" or "24"
bool parse_prefix(const std::string &text, Family family, int &to);

struct Cidr {
    Family family = Family::V4;
    uint32_t v4 = 0;            // The one that `family` says counts
    V6 v6{};
    int prefix = 0;
};
bool parse_cidr(const std::string &text, Cidr &to);     // With its prefix. The address may be any in the network
std::string cidr_text(const Cidr &cidr);
std::string network_text(const Cidr &cidr);             // The first address, without the prefix
std::string first_host_text(const Cidr &cidr);
std::string last_host_text(const Cidr &cidr);
std::string broadcast_text(const Cidr &cidr);           // Empty where there is none: IPv6, /31 and /32
std::string host_count_text(const Cidr &cidr);          // IPv4 "254", IPv6 "2^64"

bool parse_port(const std::string &text, bool allow_zero, int &to);
const char *port_name(int port);                        // Of a well-known one, or nullptr

using Mac = std::array<uint8_t, 6>;
// Six pairs of hex digits with ':' or '-' between all of them, or nothing between any
bool parse_mac(const std::string &text, Mac &to);
std::string mac_text(const Mac &mac, char separator = ':');     // 0 for none
inline bool is_multicast(const Mac &mac) { return mac[0] & 1; }
inline bool is_local(const Mac &mac) { return mac[0] & 2; }     // Made up by a program, not given by a manufacturer

enum class HostKind : uint8_t { None, Name, V4, V6 };           // None: it is neither
// A name has labels of 1 to 63 letters, digits and hyphens, no hyphen at their ends, and at most 253 characters. If its
// last label is a number, it can only be an address: 10.0.0.256 is neither.
HostKind host_kind(const std::string &text);

float signal_share(int dbm);        // -90 and below is 0, -30 and above is 1
int signal_bars(float share);       // 0 to 4. 0 only for nothing at all

} // namespace net

} // namespace arx
