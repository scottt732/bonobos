#include "../letters.hpp"

#include <algorithm>
#include <utility>

namespace arx {

namespace letters {

// How many bytes the letter at `at` has, or 0 if it isn't UTF-8
static size_t length_at(const std::string &text, size_t at)
{
    const auto byte = [&](size_t i) { return i < text.size() ? static_cast<uint8_t>(text[i]) : uint8_t{0}; };
    const uint8_t lead = byte(at), next = byte(at + 1);
    if (lead < 0x80) {
        return 1;
    }
    const size_t length = lead >= 0xC2 && lead <= 0xDF ? 2 : lead >= 0xE0 && lead <= 0xEF ? 3 : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
    for (size_t i = 1; i < length; i++) {
        if ((byte(at + i) & 0xC0) != 0x80) {
            return 0;
        }
    }
    // Longer than needed, half of a pair, or beyond the last one
    const bool wrong = (lead == 0xE0 && next < 0xA0) || (lead == 0xED && next > 0x9F) || (lead == 0xF0 && next < 0x90) || (lead == 0xF4 && next > 0x8F);
    return wrong ? 0 : length;
}

static size_t step(const std::string &text, size_t at)
{
    return at + std::max<size_t>(1, length_at(text, at));
}

bool is_text(const std::string &text)
{
    for (size_t at = 0; at < text.size(); at = step(text, at)) {
        const auto byte = static_cast<uint8_t>(text[at]);
        if (length_at(text, at) == 0 || byte < 0x20 || byte == 0x7F || (byte == 0xC2 && static_cast<uint8_t>(text[at + 1]) < 0xA0)) {
            return false;
        }
    }
    return true;
}

int count(const std::string &text)
{
    int all = 0;
    for (size_t at = 0; at < text.size(); at = step(text, at)) {
        all++;
    }
    return all;
}

size_t place(const std::string &text, int index)
{
    size_t at = 0;
    for (; index > 0 && at < text.size(); index--) {
        at = step(text, at);
    }
    return at;
}

std::string at(const std::string &text, int index)
{
    const size_t from = place(text, index);
    return index < 0 || from >= text.size() ? std::string() : text.substr(from, step(text, from) - from);
}

std::string first(const std::string &text, int count)
{
    return text.substr(0, place(text, count));
}

std::string put(const std::string &text, int index, const std::string &letter)
{
    std::string to;
    to.reserve(text.size() + letter.size());
    const size_t from = place(text, index);
    to.append(text, 0, from).append(letter).append(text, from + at(text, index).size(), std::string::npos);
    return to;
}

void wipe(std::string &secret)
{
    secret.resize(secret.capacity());           // Within its room, so nothing moves
    volatile char *at = &secret[0];             // Or a compiler would leave out what nobody reads
    for (size_t i = 0; i < secret.size(); i++) {
        at[i] = 0;
    }
    secret.clear();
}

// In one piece of memory from the start, so that no half of a secret stays behind
std::string insert(const std::string &text, int index, const std::string &letter)
{
    std::string to;
    to.reserve(text.size() + letter.size());
    const size_t at = place(text, index);
    to.append(text, 0, at).append(letter).append(text, at, std::string::npos);
    return to;
}

std::string remove(const std::string &text, int index)
{
    const size_t from = place(text, index), size = at(text, index).size();
    std::string to;
    to.reserve(text.size());
    to.append(text, 0, from).append(text, from + size, std::string::npos);
    return to;
}

std::string upper(const std::string &text)
{
    std::string to = text;
    for (char &letter : to) {
        letter = letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    }
    return to;
}

bool found(const std::string &text, const std::string &wanted)
{
    const std::string in = upper(text), all = upper(wanted);
    for (size_t from = 0; from < all.size();) {
        const size_t end = std::min(all.find(' ', from), all.size());
        if (end > from && in.find(all.substr(from, end - from)) == std::string::npos) {
            return false;
        }
        from = end + 1;
    }
    return true;
}

std::string turned(const std::string &text, int index, int steps, const std::string &wheel, int most)
{
    const int all = count(text), of = count(wheel);
    const bool free = index >= all, end = index + 1 >= all;
    if (!of || !steps || (free && all >= most)) {
        return text;
    }
    const int places = of + (end ? 1 : 0);          // Nothing comes after the last one
    const std::string letter = at(text, index);
    int now = free ? of : -1;
    for (int i = 0; i < of && !free; i++) {
        now = at(wheel, i) == letter ? i : now;
    }
    if (now < 0) {                                  // One that the wheel doesn't have: before the first, and after the last
        now = steps > 0 ? -1 : 0;
    }
    const int to = ((now + steps % places) % places + places) % places;
    const std::string next = to < of ? at(wheel, to) : std::string();
    return free ? insert(text, all, next) : put(text, index, next);
}

} // namespace letters

// --- Keys ---------------------------------------------------------------------------------------------------------

static KeyRow row_of(const char *types)
{
    KeyRow row;
    for (; *types; types++) {
        row.keys.push_back({KeyCap::Does::Type, std::string(1, *types)});
    }
    return row;
}

static KeyRow with_ends(const char *types, bool shift, float width)
{
    KeyRow row = row_of(types);
    if (shift) {
        row.keys.insert(row.keys.begin(), {KeyCap::Does::Shift, {}, width});
    }
    row.keys.push_back({KeyCap::Does::Delete, {}, width});
    return row;
}

bool has_pages(KeyLayout layout)
{
    return layout == KeyLayout::Text || layout == KeyLayout::Email || layout == KeyLayout::Url;
}

int keys_across(KeyLayout layout, KeyShape shape)
{
    if (shape == KeyShape::Tiny) {
        return 13;
    }
    return layout == KeyLayout::Hex ? 4 : !has_pages(layout) ? 3 : shape == KeyShape::Round ? 7 : 10;
}

KeyPage page_after(KeyPage page)
{
    return page == KeyPage::Letters ? KeyPage::Numbers : page == KeyPage::Numbers ? KeyPage::Signs : KeyPage::Letters;
}

// The signs that a layout has in its last row, on every page
static const char *low_types(KeyLayout layout)
{
    return !has_pages(layout) ? "" : layout == KeyLayout::Text ? " " : layout == KeyLayout::Email ? "@.-" : ".-/";
}

// What isn't a letter, a number or a sign
static KeyRow low_row(KeyLayout layout, KeyPage page, KeyShape shape)
{
    const bool tiny = shape == KeyShape::Tiny, wide = shape == KeyShape::Wide;
    KeyRow row;
    row.low = true;
    if (!has_pages(layout)) {
        row.keys = {{KeyCap::Does::Delete, {}, tiny ? 3.0f : 1.4f}, {KeyCap::Does::Done, {}, tiny ? 3.0f : 1.4f}};
        return row;
    }
    if (tiny && page == KeyPage::Letters) {
        row.keys.push_back({KeyCap::Does::Shift, {}, 1.4f});
    }
    if (tiny) {
        row.keys.push_back({KeyCap::Does::Delete, {}, 1.4f});
    }
    row.keys.push_back({KeyCap::Does::Page, {}, tiny ? 3.2f : 1.4f});
    for (const char *type = low_types(layout); *type; type++) {
        row.keys.push_back({KeyCap::Does::Type, std::string(1, *type), *type == ' ' ? (wide ? 6.4f : tiny ? 3.6f : 2.2f) : 1});
    }
    row.keys.push_back({KeyCap::Does::Done, {}, tiny ? 2.4f : wide ? 2.0f : 1.4f});
    return row;
}

std::vector<KeyRow> keys_of(KeyLayout layout, KeyPage page, KeyShape shape)
{
    const bool round = shape == KeyShape::Round, tiny = shape == KeyShape::Tiny;
    std::vector<KeyRow> rows;
    if (layout == KeyLayout::Digits) {
        rows = tiny ? std::vector<KeyRow>{row_of("12345"), row_of("67890")} : std::vector<KeyRow>{row_of("123"), row_of("456"), row_of("789"), row_of("0")};
    } else if (layout == KeyLayout::Number) {
        rows = tiny ? std::vector<KeyRow>{row_of("123456"), row_of("7890.-")} : std::vector<KeyRow>{row_of("123"), row_of("456"), row_of("789"), row_of(".0-")};
    } else if (layout == KeyLayout::Hex) {
        rows = tiny ? std::vector<KeyRow>{row_of("01234567"), row_of("89abcdef")} : std::vector<KeyRow>{row_of("0123"), row_of("4567"), row_of("89ab"), row_of("cdef")};
    } else if (page == KeyPage::Letters) {
        rows = tiny ? std::vector<KeyRow>{row_of("abcdefghijklm"), row_of("nopqrstuvwxyz")} :
               round ? std::vector<KeyRow>{row_of("abcdefg"), row_of("hijklmn"), row_of("opqrstu"), with_ends("vwxyz", true, 1)} :
                       std::vector<KeyRow>{row_of("qwertyuiop"), row_of("asdfghjkl"), with_ends("zxcvbnm", true, 1.5f)};
    } else if (page == KeyPage::Numbers) {
        rows = tiny ? std::vector<KeyRow>{row_of("1234567890-/:"), row_of(";()&@\".,?!'*+")} :
               round ? std::vector<KeyRow>{row_of("1234567"), row_of("890-/:;"), row_of("()&@\".,"), with_ends("?!'*+=", false, 1)} :
                       std::vector<KeyRow>{row_of("1234567890"), row_of("-/:;()&@\""), with_ends(".,?!'*+=", false, 1.5f)};
    } else {
        rows = tiny ? std::vector<KeyRow>{row_of("#$%^_[]{}\\"), row_of("<>|~`=")} :
               round ? std::vector<KeyRow>{row_of("#$%^_"), row_of("[]{}\\"), row_of("<>|~`"), with_ends("", false, 1.5f)} :
                       std::vector<KeyRow>{row_of("#$%^_[]{}\\"), row_of("<>|~`"), with_ends("", false, 1.5f)};
    }
    // What is in the last row isn't there a second time, as a key is known by what it types
    const std::string low = low_types(layout);
    for (KeyRow &row : rows) {
        row.keys.erase(std::remove_if(row.keys.begin(), row.keys.end(), [&](const KeyCap &key) { return key.does == KeyCap::Does::Type && low.find(key.text) != std::string::npos; }), row.keys.end());
    }
    rows.push_back(low_row(layout, page, shape));
    return rows;
}

std::string wheel_of(KeyLayout layout)
{
    // The end of each is next to nothing: what a text of this kind goes on with
    static const char *const wheels[] = {
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-_'\"!?@&()/:;+*=#$%<>[]{}\\|^~` ",
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_+!#$%&'*/=?^`{|}~\"(),:;<>[]\\.@",
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_~?&=%#+@!$'()*,;\"<>[]{}\\|^`:-/.",
        "0123456789-.",
        "0123456789abcdef",
        "0123456789",
    };
    return wheels[static_cast<int>(layout)];
}

bool has_key(KeyLayout layout, const std::string &letter)
{
    return letters::count(letter) == 1 && wheel_of(layout).find(letter) != std::string::npos;
}

// --- Bytes --------------------------------------------------------------------------------------------------------

namespace octets {

static int value_of(char letter)
{
    return letter >= '0' && letter <= '9' ? letter - '0' : letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : letter >= 'A' && letter <= 'F' ? letter - 'A' + 10 : -1;
}

bool is_digit(char letter)
{
    return value_of(letter) >= 0;
}

bool parse(const std::string &text, int count, Bytes &to)
{
    Bytes bytes;
    char separator = 0;
    int group = 0, since = 0;           // Bytes between two separators, and after the last one
    for (size_t i = 0; i < text.size();) {
        const char letter = text[i];
        if (letter == ':' || letter == '-' || letter == ' ') {
            const bool fits = separator ? letter == separator && since == group : since > 0;
            if (!fits) {
                return false;
            }
            separator = letter;
            group = since;
            since = 0;
            i++;
            continue;
        }
        const int high = value_of(letter), low = i + 1 < text.size() ? value_of(text[i + 1]) : -1;
        if (high < 0 || low < 0 || (separator && since == group) || static_cast<int>(bytes.size()) >= count) {
            return false;
        }
        bytes.push_back(static_cast<uint8_t>(high << 4 | low));
        since++;
        i += 2;
    }
    if (static_cast<int>(bytes.size()) != count || (separator && !since)) {
        return false;
    }
    to = std::move(bytes);
    return true;
}

std::string text(const Bytes &bytes, char separator, int group)
{
    std::string out;
    for (size_t i = 0; i < bytes.size(); i++) {
        if (i && separator && i % static_cast<size_t>(std::max(1, group)) == 0) {
            out += separator;
        }
        out += "0123456789abcdef"[bytes[i] >> 4];
        out += "0123456789abcdef"[bytes[i] & 15];
    }
    return out;
}

} // namespace octets

} // namespace arx
