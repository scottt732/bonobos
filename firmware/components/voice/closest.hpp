#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Which device answers when several hear the same wake word: the one that heard it the loudest. The rules are those of
// Kiosk Satellite, so that its kiosks and this device come to the same answer. Plain C++ so it can be tested on a computer.
namespace voice {

// How far a wake word stood out from the room, which says more than loudness: microphones differ
class Loudness {
public:
    static constexpr int FRAME_MS = 20;

    void clear();
    // Takes the loudness of the next 20 ms in decibels, where the loudest sound possible is 90
    void add(float db);
    // For a word that was just said, in tenths of a decibel. Empty when there was too little sound.
    std::optional<int> tenths() const;

private:
    static constexpr int KEPT = 3000 / FRAME_MS;
    std::array<float, KEPT> _levels;
    int _count = 0, _next = 0;
};

struct Claim {
    std::string device;         // Its random id
    int64_t number = 0;         // Claims are sent more than once
    std::string word;
    int tenths = 0;
    std::string address;
    int64_t at_ms = 0;          // When it came in, or when this device made it
};

class Claims {
public:
    static constexpr int WINDOW_MS = 400;           // To wait for the others. What Kiosk Satellite comes with.

    void add(Claim claim);
    // The best claim that beats this device's, among those within the window
    const Claim *better(const Claim &mine) const;
    // The same for devices that were slower. They go by this device's claim and answer, so it has to stop.
    const Claim *better_late(const Claim &mine) const;
    int rivals(const Claim &mine) const;

private:
    std::vector<Claim> _claims;

    const Claim *best(const Claim &mine, int64_t from_ms, int64_t to_ms) const;
};

// Case and spaces don't matter
std::string plain_word(const std::string &word);

} // namespace voice
