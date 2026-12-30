#include "../decks.hpp"

#include <algorithm>
#include <utility>

namespace arx::decks {

const char *id_of(Suit suit)
{
    static const char *const all[] = {"spades", "hearts", "diamonds", "clubs"};
    return all[static_cast<int>(suit)];
}

const char *id_of_rank(int rank)
{
    static const char *const all[] = {"joker", "ace", "2", "3", "4", "5", "6", "7", "8", "9", "10", "jack", "queen", "king"};
    return all[std::clamp(rank, 0, 13)];
}

std::string code(const CardFace &card)
{
    static const char *const ranks[] = {"", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    return card.is_joker() ? card.is_red() ? "JOKER-RED" : "JOKER" : ranks[std::clamp(card.rank, 1, 13)] + std::string(1, "SHDC"[static_cast<int>(card.suit)]);
}

bool parse(const std::string &text, CardFace &to)
{
    std::string capitals = text;
    for (char &letter : capitals) {
        letter = letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    }
    for (const bool red : {false, true}) {
        const CardFace joker = {red ? Suit::Hearts : Suit::Spades, JOKER};
        if (capitals == code(joker)) {
            to = joker;
            return true;
        }
    }
    for (const CardFace &one : deck()) {
        if (capitals == code(one)) {
            to = one;
            return true;
        }
    }
    return false;
}

std::vector<CardFace> deck(int jokers, int copies)
{
    std::vector<CardFace> all;
    for (int copy = 0; copy < std::clamp(copies, 1, 100); copy++) {
        for (const Suit suit : {Suit::Spades, Suit::Hearts, Suit::Diamonds, Suit::Clubs}) {
            for (int rank = ACE; rank <= KING; rank++) {
                all.push_back({suit, rank});
            }
        }
        for (int i = 0; i < std::clamp(jokers, 0, 100); i++) {
            all.push_back({i % 2 ? Suit::Hearts : Suit::Spades, JOKER});
        }
    }
    return all;
}

// The triple 13, 17, 5 of G. Marsaglia's "Xorshift RNGs", and the seed that goes with it in most places. Both from memory: the paper itself wasn't read. test/decks has the numbers that are quoted for that seed
uint32_t Dice::next()
{
    _now ^= _now << 13;
    _now ^= _now >> 17;
    _now ^= _now << 5;
    return _now;
}

// It gives 1 to 4294967295, so one less is from 0 on. What is beyond the last whole number of times is thrown again, or the first few would be likelier
int Dice::below(int count)
{
    if (count <= 1) {
        return 0;
    }
    const uint32_t many = static_cast<uint32_t>(count), all = 4294967295u, end = all - all % many;
    uint32_t one = next() - 1;
    while (one >= end) {
        one = next() - 1;
    }
    return static_cast<int>(one % many);
}

std::vector<int> shuffled(int count, uint32_t seed)
{
    std::vector<int> all;
    for (int i = 0; i < count; i++) {
        all.push_back(i);
    }
    Dice dice(seed);
    for (int i = count - 1; i > 0; i--) {
        std::swap(all[static_cast<size_t>(i)], all[static_cast<size_t>(dice.below(i + 1))]);
    }
    return all;
}

std::vector<CardFace> shuffle(const std::vector<CardFace> &cards, uint32_t seed)
{
    std::vector<CardFace> all;
    for (const int from : shuffled(static_cast<int>(cards.size()), seed)) {
        all.push_back(cards[static_cast<size_t>(from)]);
    }
    return all;
}

// As on every deck of the English pattern: three columns. Four at the sides are at thirds, and those between two rows lie halfway
std::vector<Pip> pips(int rank)
{
    constexpr float LEFT = 0, MIDDLE = 0.5f, RIGHT = 1, THIRD = 1.0f / 3, SIXTH = 1.0f / 6;
    std::vector<Pip> all;
    const auto add = [&](float x, float y) { all.push_back({x, y, y > 0.5f + 1e-3f}); };
    const auto both = [&](float y) { add(LEFT, y), add(RIGHT, y); };
    switch (rank) {
    case 1: add(MIDDLE, 0.5f); break;
    case 3: add(MIDDLE, 0.5f); [[fallthrough]];
    case 2: add(MIDDLE, 0), add(MIDDLE, 1); break;
    case 5: add(MIDDLE, 0.5f); [[fallthrough]];
    case 4: both(0), both(1); break;
    case 8: add(MIDDLE, 0.75f); [[fallthrough]];
    case 7: add(MIDDLE, 0.25f); [[fallthrough]];
    case 6: both(0), both(0.5f), both(1); break;
    case 9: add(MIDDLE, 0.5f); [[fallthrough]];
    case 10:
        both(0), both(THIRD), both(2 * THIRD), both(1);
        if (rank == 10) {
            add(MIDDLE, SIXTH), add(MIDDLE, 1 - SIXTH);
        }
        break;
    default: break;
    }
    std::stable_sort(all.begin(), all.end(), [](const Pip &a, const Pip &b) { return a.y < b.y || (a.y == b.y && a.x < b.x); });
    return all;
}

} // namespace arx::decks
