#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Text by its letters, keys to type it with, and bytes in hex
namespace arx {

// This needs only the standard library, not LVGL or the rest of the kit. Text is UTF-8, and a letter is one code point: an e
// with its accent is one, and so is an emoji. A byte that isn't UTF-8 counts as a letter of its own, so nothing gets lost.
namespace letters {

bool is_text(const std::string &text);                          // UTF-8 without control characters: one line
int count(const std::string &text);
size_t place(const std::string &text, int index);               // Where a letter begins, in bytes. The end if there are fewer
std::string at(const std::string &text, int index);             // One letter, or empty
std::string first(const std::string &text, int count);          // So many
std::string put(const std::string &text, int index, const std::string &letter);         // In place of the one that is there
void wipe(std::string &secret);                 // Overwrites it, all the room that it has, and empties it. For what is nobody's business
std::string insert(const std::string &text, int index, const std::string &letter);      // Before it
std::string remove(const std::string &text, int index);
std::string upper(const std::string &text);                     // a to z only
// Whether each word of `wanted` is somewhere in the text. Capitals and small letters are the same, for a to z only
bool found(const std::string &text, const std::string &wanted);

// A letter is chosen from a wheel. The last place of a text, and the free one after it, can also have nothing in them: that is how
// it gets longer and shorter. Returns the text after so many steps at this place. `most`: letters that there may be
std::string turned(const std::string &text, int index, int steps, const std::string &wheel, int most);

} // namespace letters

enum class KeyLayout : uint8_t {
    Text,           // Letters, numbers and signs
    Email,          // The same, with @ and . beside each other, and without a space
    Url,            // The same, with . - and /, and without a space
    Number,         // 0 to 9, point and minus
    Hex,            // 0 to 9 and a to f
    Digits,         // 0 to 9 and nothing else
};
enum class KeyPage : uint8_t { Letters, Numbers, Signs };
enum class KeyShape : uint8_t {
    Wide,           // Ten beside each other, as on a typewriter
    Round,          // Seven, by the alphabet: for a round screen
    Tiny,           // Thirteen, by the alphabet, in few rows
};

struct KeyCap {
    enum class Does : uint8_t { Type, Shift, Delete, Page, Done } does = Does::Type;
    std::string text{};         // What it types
    float width = 1;            // Of one key
};
struct KeyRow {
    std::vector<KeyCap> keys{};
    bool low = false;           // The last one, which is narrower on a round screen
};
// Always as many rows on each page, so that what is in the last one stays where it is. No page has two keys that type the same
std::vector<KeyRow> keys_of(KeyLayout layout, KeyPage page, KeyShape shape);
int keys_across(KeyLayout layout, KeyShape shape);
KeyPage page_after(KeyPage page);                               // Letters, numbers, signs, and letters again
bool has_pages(KeyLayout layout);
bool has_key(KeyLayout layout, const std::string &letter);      // On any page, also with shift
std::string wheel_of(KeyLayout layout);                         // All that it has, for a dial

namespace octets {

using Bytes = std::vector<uint8_t>;
// So many bytes, each as two digits, in capitals or not. ':', '-' or a space may be between bytes: the same one everywhere, at
// equal distances. Returns false for anything else, and then changes nothing.
bool parse(const std::string &text, int count, Bytes &to);
std::string text(const Bytes &bytes, char separator = 0, int group = 1);      // 0 for none. `group`: bytes between two
bool is_digit(char letter);

} // namespace octets

} // namespace arx
