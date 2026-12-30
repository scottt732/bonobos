#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "constants.hpp"

// The words that the kit says itself, on the screen and to others. What an app gives it is the app's
namespace arx {

// This needs only the standard library. The ids stay as they are, and other platforms have the same ones: ../catalogue/cases/words.json.
// Why a value won't do has words of its own: reasons.hpp
struct Word {
    const char *id;
    const char *words;          // In English. {n} and the like are where values go
    const char *one;            // The same where {n} is 1, or nullptr if there is no difference. {n} is what is counted
    const char *used;           // Where it is said
    bool read_out = false;      // Only for who doesn't see the screen. This kit has nothing that says it, other platforms do
};
Constants<Word> all_words();

// Other words than the English ones, for all stages. `count` is what {n} is, for languages that say it in another way for 2 or 5, and
// empty for words without it. They keep their {n}: what goes there is put in afterwards. Give back an empty text for an id that they
// don't have. Say it before anything is made
void set_words(std::function<std::string(const std::string &id, const std::string &count)> words);

// What the count of something is that isn't a number, such as 2^64: a language says it as it says this many
constexpr const char *FOR_MANY = "100";

using Fillings = std::vector<std::pair<const char *, std::string>>;
std::string word(const std::string &id, const Fillings &with = {});
std::string filled_in(std::string words, const Fillings &with);         // Each {name} with what is given for it
// Parts read out after each other. Those that are empty are left out
std::string joined(const std::vector<std::string> &parts);              // "Outside, 7 C, +2"
std::string sentences(const std::vector<std::string> &parts);           // "Delete it? It is gone from everywhere"

} // namespace arx
