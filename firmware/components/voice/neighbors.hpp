#pragma once

#include <string>

#include "closest.hpp"

// The other devices at home that listen for wake words, over the local network. They speak the protocol of Kiosk
// Satellite's "wake word arbitration": JSON in UDP packets on port 2330, without any setup.
namespace voice::neighbors {

void start();

// Those heard from in the last half hour
int count();

// Tells the others how well this device heard a word. Repeat it twice, as packets get lost.
Claim claim(const std::string &word, int tenths);
void repeat(const Claim &claim);

// Once the window is over. Whether this device answers.
bool won(const Claim &mine);
// Until another window is over. Whether a slower device turned out to be closer.
bool overtaken(const Claim &mine);

} // namespace voice::neighbors
