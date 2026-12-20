#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/**
 * Words that make the device listen. They are models for microWakeWord, as <name>.tflite with <name>.json, in the
 * folder `wakewords` of the memory card or among those that come with BonobOS. The ones in use are copied to the
 * built-in flash, so they work without the card.
 */
namespace wake_word {

constexpr int MAX_IN_USE = 3;

struct Word {
    std::string id;             // File name without its ending
    std::string name;
    bool on_card = false;       // Otherwise it came with BonobOS, or its file on the card is gone
    bool in_use = false;
};

/** Loads the words in use. After flash_files and card_files. */
void start();

/** Calls back from another task, with LVGL locked */
void list(std::function<void(std::vector<Word>)> done);

/** Starts or stops using a word. Calls back like list(), with why not, or null. */
void use(const Word &word, bool on, std::function<void(const char *error)> done);

/** The words in use, listening. Only one task may use it. */
class Ears {
public:
    virtual ~Ears() = default;
    virtual void forget() = 0;                                  // Before sound that doesn't follow on
    /** The word that was just said, or empty. Takes sound at 16 kHz and needs 10 KB of stack. */
    virtual std::string hear(const int16_t *samples, size_t count) = 0;
};

/** Null when no word is in use. Another one after a change. */
std::shared_ptr<Ears> ears();

/** How close the sound of the last seconds came to a word, from 0 to 1 */
float closeness();

} // namespace wake_word
