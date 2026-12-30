#include "../qr.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <utility>

namespace arx {

namespace qr {

struct Blocks {
    int correction, count;              // Codewords of correction in each block, and how many blocks
};
// Table 9 of the standard, by level and version
static constexpr Blocks BLOCKS[4][LARGEST] = {
    {{7, 1}, {10, 1}, {15, 1}, {20, 1}, {26, 1}, {18, 2}, {20, 2}, {24, 2}, {30, 2}, {18, 4}},
    {{10, 1}, {16, 1}, {26, 1}, {18, 2}, {24, 2}, {16, 4}, {18, 4}, {22, 4}, {22, 5}, {26, 5}},
    {{13, 1}, {22, 1}, {18, 2}, {26, 2}, {18, 4}, {24, 4}, {18, 6}, {22, 6}, {20, 8}, {24, 8}},
    {{17, 1}, {28, 1}, {22, 2}, {16, 4}, {22, 4}, {28, 4}, {26, 5}, {26, 6}, {24, 8}, {28, 8}},
};
static constexpr int CODEWORDS[LARGEST] = {26, 44, 70, 100, 134, 172, 196, 242, 292, 346};
// Where the middle of the small squares is, besides 6
static constexpr int SQUARES[LARGEST][2] = {{0, 0}, {18, 0}, {22, 0}, {26, 0}, {30, 0}, {34, 0}, {22, 38}, {24, 42}, {26, 46}, {28, 50}};

static const Blocks &blocks_of(int version, Level level)
{
    return BLOCKS[static_cast<int>(level)][version - 1];
}

static int data_codewords(int version, Level level)
{
    const Blocks &blocks = blocks_of(version, level);
    return CODEWORDS[version - 1] - blocks.correction * blocks.count;
}

// Bits for how long it is, after the four that say that these are bytes
static int length_bits(int version)
{
    return version < 10 ? 8 : 16;
}

int most_bytes(int version, Level level)
{
    return version < 1 || version > LARGEST ? 0 : (data_codewords(version, level) * 8 - 4 - length_bits(version)) / 8;
}

static int times(int a, int b)
{
    int all = 0;
    for (; b; b >>= 1) {
        all ^= b & 1 ? a : 0;
        a = a << 1 ^ (a & 0x80 ? 0x11D : 0);
    }
    return all;
}

std::vector<uint8_t> correction(const std::vector<uint8_t> &data, int count)
{
    std::vector<uint8_t> generator(static_cast<size_t>(count)), rest(static_cast<size_t>(count));
    generator.back() = 1;                                   // The factor before the highest power is 1, and left out
    int root = 1;
    for (int i = 0; i < count; i++) {
        for (size_t j = 0; j < generator.size(); j++) {
            generator[j] = static_cast<uint8_t>(times(generator[j], root) ^ (j + 1 < generator.size() ? generator[j + 1] : 0));
        }
        root = times(root, 2);
    }
    for (const uint8_t one : data) {
        const int by = one ^ rest[0];
        rest.erase(rest.begin());
        rest.push_back(0);
        for (size_t j = 0; j < rest.size(); j++) {
            rest[j] = static_cast<uint8_t>(rest[j] ^ times(generator[j], by));
        }
    }
    return rest;
}

// What is left after dividing by a polynomial, behind the value itself
static int with_rest(int value, int bits, int by)
{
    int rest = value;
    for (int i = 0; i < bits; i++) {
        rest = rest << 1 ^ (rest >> (bits - 1) & 1 ? by : 0);
    }
    return value << bits | (rest & ((1 << bits) - 1));
}

int format_bits(Level level, int mask)
{
    static constexpr int names[] = {1, 0, 3, 2};            // In the standard's order
    return with_rest(names[static_cast<int>(level)] << 3 | mask, 10, 0x537) ^ 0x5412;
}

int version_bits(int version)
{
    return with_rest(version, 12, 0x1F25);
}

class Drawing {
public:
    Drawing(int version, Level level) : _level(level), _size(17 + 4 * version), _dark(static_cast<size_t>(_size * _size)), _fixed(_dark.size())
    {
        for (int i = 0; i < _size; i++) {                   // The two lines that count the dots
            fix(6, i, i % 2 == 0);
            fix(i, 6, i % 2 == 0);
        }
        for (const auto &[x, y] : {std::pair<int, int>{3, 3}, {_size - 4, 3}, {3, _size - 4}}) {
            for (int dy = -4; dy <= 4; dy++) {
                for (int dx = -4; dx <= 4; dx++) {
                    const int away = std::max(std::abs(dx), std::abs(dy));
                    fix(x + dx, y + dy, away != 2 && away != 4);
                }
            }
        }
        const int all[] = {6, SQUARES[version - 1][0], SQUARES[version - 1][1]}, last = _size - 7;
        for (const int x : all) {
            for (const int y : all) {
                const bool corner = (x == 6 && y == 6) || (x == 6 && y == last) || (x == last && y == 6);
                for (int dy = -2; x && y && !corner && dy <= 2; dy++) {
                    for (int dx = -2; dx <= 2; dx++) {
                        fix(x + dx, y + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
                    }
                }
            }
        }
        format(0);                                          // Its place, for now
        for (int i = 0; version >= 7 && i < 18; i++) {
            const bool dark = version_bits(version) >> i & 1;
            fix(_size - 11 + i % 3, i / 3, dark);
            fix(i / 3, _size - 11 + i % 3, dark);
        }
    }

    void format(int mask)
    {
        const int bits = format_bits(_level, mask);
        const auto bit = [&](int i) { return (bits >> i & 1) != 0; };
        for (int i = 0; i < 15; i++) {
            fix(8, i < 6 ? i : i < 8 ? i + 1 : _size - 15 + i, bit(i));
            fix(i < 8 ? _size - 1 - i : i < 9 ? 7 : 14 - i, 8, bit(i));
        }
        fix(8, _size - 8, true);
    }

    // In columns of two from the right, up and down, around all that is fixed
    void fill(const std::vector<uint8_t> &codewords)
    {
        size_t at = 0;
        for (int right = _size - 1; right >= 1; right -= 2) {
            right -= right == 6 ? 1 : 0;
            for (int step = 0; step < _size; step++) {
                for (const int x : {right, right - 1}) {
                    const int y = (right + 1) & 2 ? step : _size - 1 - step;
                    if (!_fixed[place(x, y)]) {
                        _dark[place(x, y)] = at < codewords.size() * 8 && (codewords[at / 8] >> (7 - at % 8) & 1);
                        at++;
                    }
                }
            }
        }
    }

    void mask(int which)                                    // Twice is as before
    {
        for (int y = 0; y < _size; y++) {
            for (int x = 0; x < _size; x++) {
                const bool turned[] = {(x + y) % 2 == 0, y % 2 == 0, x % 3 == 0, (x + y) % 3 == 0, (x / 3 + y / 2) % 2 == 0, x * y % 2 + x * y % 3 == 0, (x * y % 2 + x * y % 3) % 2 == 0, ((x + y) % 2 + x * y % 3) % 2 == 0};
                if (turned[which] && !_fixed[place(x, y)]) {
                    _dark[place(x, y)] ^= 1;
                }
            }
        }
    }

    // The standard's four rules for what is hard to read
    int hardness() const
    {
        int all = 0, dark = 0;
        for (const bool across : {true, false}) {
            for (int i = 0; i < _size; i++) {
                const auto at = [&](int j) { return across ? _dark[place(j, i)] : _dark[place(i, j)]; };
                int run = 0;
                for (int j = 0; j < _size; j++) {           // Five or more alike
                    run = j && at(j) == at(j - 1) ? run + 1 : 1;
                    all += run == 5 ? 3 : run > 5 ? 1 : 0;
                }
                for (int j = 0; j + 7 <= _size; j++) {      // What looks like one of the large squares, with four light ones beside it. Outside all is light
                    static constexpr uint8_t square[] = {1, 0, 1, 1, 1, 0, 1};
                    bool like = true;
                    for (int k = 0; k < 7 && like; k++) {
                        like = at(j + k) == square[k];
                    }
                    for (const bool before : {true, false}) {
                        bool light = like;
                        for (int k = 1; k <= 4 && light; k++) {
                            const int beside = before ? j - k : j + 6 + k;
                            light = beside < 0 || beside >= _size || !at(beside);
                        }
                        all += light ? 40 : 0;
                    }
                }
            }
        }
        for (int y = 0; y < _size; y++) {
            for (int x = 0; x < _size; x++) {
                const uint8_t here = _dark[place(x, y)];
                dark += here;
                all += x + 1 < _size && y + 1 < _size && here == _dark[place(x + 1, y)] && here == _dark[place(x, y + 1)] && here == _dark[place(x + 1, y + 1)] ? 3 : 0;
            }
        }
        const int count = _size * _size;
        return all + 10 * (std::abs(dark * 20 - count * 10) / count);       // Each five percent away from half
    }

    const std::vector<uint8_t> &dots() const { return _dark; }
    int size() const { return _size; }

private:
    size_t place(int x, int y) const { return static_cast<size_t>(y * _size + x); }
    void fix(int x, int y, bool dark)
    {
        if (x >= 0 && y >= 0 && x < _size && y < _size) {
            _dark[place(x, y)] = dark;
            _fixed[place(x, y)] = 1;
        }
    }
    Level _level;
    int _size;
    std::vector<uint8_t> _dark, _fixed;
};

// Four bits that say that these are bytes, how many, the bytes, and what fills it up
static std::vector<uint8_t> data_of(const std::string &text, int version, Level level)
{
    std::vector<uint8_t> all(static_cast<size_t>(data_codewords(version, level)));
    size_t at = 0;
    const auto put = [&](int value, int bits) {
        for (int i = bits - 1; i >= 0; i--, at++) {
            all[at / 8] = static_cast<uint8_t>(all[at / 8] | (value >> i & 1) << (7 - at % 8));
        }
    };
    put(4, 4);
    put(static_cast<int>(text.size()), length_bits(version));
    for (const char letter : text) {
        put(static_cast<uint8_t>(letter), 8);
    }
    at = std::min(at + 4, all.size() * 8);
    bool odd = false;
    for (size_t i = (at + 7) / 8; i < all.size(); i++) {
        all[i] = odd ? 0x11 : 0xEC;
        odd = !odd;
    }
    return all;
}

// In blocks, each with its correction, and then the first of each, the second of each, and so on
static std::vector<uint8_t> woven(const std::vector<uint8_t> &data, int version, Level level)
{
    const Blocks &blocks = blocks_of(version, level);
    const size_t count = static_cast<size_t>(blocks.count), shorter = data.size() / count, longer = data.size() % count;
    std::vector<std::vector<uint8_t>> parts, corrections;
    size_t from = 0;
    for (size_t i = 0; i < count; i++) {                    // The longer ones come last
        const size_t length = shorter + (i >= count - longer ? 1 : 0);
        parts.emplace_back(data.begin() + static_cast<std::ptrdiff_t>(from), data.begin() + static_cast<std::ptrdiff_t>(from + length));
        corrections.push_back(correction(parts.back(), blocks.correction));
        from += length;
    }
    std::vector<uint8_t> all;
    for (const auto *each : {&parts, &corrections}) {
        for (size_t i = 0; i < each->back().size(); i++) {
            for (const std::vector<uint8_t> &part : *each) {
                if (i < part.size()) {
                    all.push_back(part[i]);
                }
            }
        }
    }
    return all;
}

bool encode(const std::string &text, Level level, Code &to, int version, int mask)
{
    const int from = version ? version : 1, last = version ? version : LARGEST;
    int fits = 0;
    for (int one = from; one <= last && !fits; one++) {
        fits = text.size() <= static_cast<size_t>(most_bytes(one, level)) && one >= 1 && one <= LARGEST ? one : 0;
    }
    if (!fits || mask > 7) {
        return false;
    }
    Drawing drawing(fits, level);
    drawing.fill(woven(data_of(text, fits, level), fits, level));
    int best = mask, least = 0;
    for (int i = 0; i < 8 && mask < 0; i++) {
        drawing.format(i);
        drawing.mask(i);
        const int hardness = drawing.hardness();
        if (best < 0 || hardness < least) {
            best = i;
            least = hardness;
        }
        drawing.mask(i);
    }
    drawing.format(best);
    drawing.mask(best);
    to = {fits, drawing.size(), best, drawing.dots()};
    return true;
}

} // namespace qr

} // namespace arx
