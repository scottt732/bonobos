#pragma once

#include <functional>
#include <string>

// The network of the computer at the cable: a network interface whose packets are messages of the link.
// tools/cable_network.py is the other side.
namespace host_link::cable_network {

/**
 * From now on this goes before Wi-Fi. Does nothing when already on.
 *
 * @param send  Called from a task of its own, for one IP packet at a time
 */
bool start(std::function<void(const std::string &packet)> send);
/** No packet is sent any more once this returns */
void stop();
bool is_on();

/** A packet from the computer */
void receive(const std::string &packet);

} // namespace host_link::cable_network
