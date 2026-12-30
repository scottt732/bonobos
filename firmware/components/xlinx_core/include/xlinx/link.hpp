// sdks/esp-idf/xlinx/xlinx_core/include/xlinx/link.hpp
#pragma once

#include <cstdint>
#include <string>
#include "esp_err.h"
#include "xlinx/link_state.hpp"

namespace xlinx {

struct LinkSettings {
    std::string uri;                // mqtt://host:1883 or mqtts://…
    std::string username;
    std::string password;
    std::string certificate{};      // In PEM: the only one to trust, instead of the public authorities
    std::string certificate_name{}; // What that is for, instead of the host in the address
};

// One connection per device. Every function may be called from any task and never waits for the network.
class Link {
public:
    static esp_err_t start(LinkConfig config, LinkSettings settings);
    static void turn(int steps);
    static void put(int steps);      // By a finger: LinkState::put
    static void turn(const std::string &control, int steps);
    static void move(const std::string &control, double share);
    static void gesture(const char *name, const std::string &target = {});
    static void gesture(const char *component, const char *name, const std::string &target, const std::string &item = {},
                        const std::string &hit = {});
    // With each move of a finger on a range that the screen draws: see LinkState::drag
    static void drag(const std::string &range, double share, const std::string &view);
    static void press(const char *component, bool held);
    // See LinkState::draws. Before start() it is kept until then, and nobody can say yet whether it fits: true
    static bool draws(const std::string &json);
    // Once a panel is drawn: see LinkState::shows_all_of
    static void shows_all_of(const std::string &view);
    static void readings(std::vector<Reading> readings);
    static void offers(std::vector<Offer> offers);
    static std::vector<LinkState::Asked> asked();
    static void done(const LinkState::Asked &asked, bool ok = true);
    static void refuse(const LinkState::Asked &asked, const std::string &why);
    // See LinkState::heard
    static std::map<std::string, Heard> heard();
    static std::optional<std::map<std::string, Heard>> heard(uint32_t &seen);
    static std::map<std::string, Happened> happened();
    static LinkState::View view();
    // LinkState::View::version without the copy: copy the view only when this changes
    static uint32_t version();
};

} // namespace xlinx
