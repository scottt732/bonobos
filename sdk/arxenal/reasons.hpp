#pragma once

#include <functional>
#include <string>
#include <vector>
#include "constants.hpp"

// Why a field won't do as it is
namespace arx {

// This needs only the standard library. The ids stay as they are, and other platforms have the same ones: ../catalogue/cases/reasons.json.
struct Reason {
    std::string id{};           // Empty: there is none, all is well
    std::string words{};        // For a person
    explicit operator bool() const { return !id.empty(); }
};

struct ReasonWords {
    const char *id, *words;     // In English. {now} is where a value goes
};
Constants<ReasonWords> all_reasons();

// Other words than the English ones, for all stages. Give back an empty text for an id that they don't have
void set_reason_words(std::function<std::string(const std::string &id)> words);
Reason because(const std::string &id);
std::string reason_words(const std::string &id);

} // namespace arx
