#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "constants.hpp"

// Playing cards without a screen: which there are, their order, a shuffle that is the same each time for the same seed, and where the signs of each lie
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit

enum class Suit : uint8_t { Spades, Hearts, Diamonds, Clubs };

struct CardFace {
    Suit suit = Suit::Spades;
    int rank = 1;                               // From 1, the ace, to 13, the king. 0: a joker
    bool operator==(const CardFace &other) const { return rank == other.rank && (rank == 0 ? is_red() == other.is_red() : suit == other.suit); }
    bool operator!=(const CardFace &other) const { return !(*this == other); }
    bool is_joker() const { return rank == 0; }
    bool is_red() const { return suit == Suit::Hearts || suit == Suit::Diamonds; }      // A joker is as its suit is
};
constexpr int ACE = 1, JACK = 11, QUEEN = 12, KING = 13, JOKER = 0;

namespace decks {

const char *id_of(Suit suit);                   // "spades"
const char *id_of_rank(int rank);               // "ace", "2" to "10", "jack", "queen", "king", "joker"
std::string code(const CardFace &card);         // "QH", "10S", "JOKER" for a black one and "JOKER-RED": short, and the same in every language
bool parse(const std::string &code, CardFace &to);     // Small letters too. False, and nothing changed, for anything else

// Spades, hearts, diamonds and clubs, each from the ace to the king, and then the jokers, black and red by turns. `copies` of all of it, one after the other
std::vector<CardFace> deck(int jokers = 0, int copies = 1);

// Numbers from a seed: xorshift with 32 bits, by G. Marsaglia, 2003. The same on every platform. They are for a game among friends, and not for money: 32 bits give 4294967296 orders, and a deck has far more
class Dice {
public:
    explicit Dice(uint32_t seed) : _now(seed ? seed : 2463534242u) {}
    uint32_t next();
    int below(int count);                       // From 0 to count - 1, each as likely

private:
    uint32_t _now;
};
// Which place each comes from: Fisher and Yates' way, from the last on. The caller hands in the seed, and no clock does
std::vector<int> shuffled(int count, uint32_t seed);
std::vector<CardFace> shuffle(const std::vector<CardFace> &cards, uint32_t seed);

struct Pip {                                    // A sign on a card, in shares of the part that has them: to the right and down
    float x, y;
    bool turned;                                // Upside down: those of the lower half
};
std::vector<Pip> pips(int rank);                // From 1 to 10. None for others

} // namespace decks

} // namespace arx
