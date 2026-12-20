#include "closest.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numeric>

namespace voice {

static constexpr int WORD_FRAMES = 1500 / Loudness::FRAME_MS;       // The word is in here
static constexpr int LOUD_FRAMES = 200 / Loudness::FRAME_MS;
static constexpr float SILENCE_DB = 90.3f - 75;                     // Below this, a microphone only says how good it is
static constexpr int64_t KEPT_MS = 2000;
static constexpr size_t MAX_CLAIMS = 32;

void Loudness::clear()
{
    _count = _next = 0;
}

void Loudness::add(float db)
{
    _levels[_next] = db;
    _next = (_next + 1) % KEPT;
    _count = std::min(_count + 1, KEPT);
}

std::optional<int> Loudness::tenths() const
{
    if (_count < LOUD_FRAMES) {
        return {};
    }
    std::vector<float> all(_count);
    for (int i = 0; i < _count; i++) {
        all[i] = _levels[(_next - _count + i + KEPT) % KEPT];
    }
    std::vector<float> word(all.end() - std::min(_count, WORD_FRAMES), all.end());
    std::partial_sort(word.begin(), word.begin() + LOUD_FRAMES, word.end(), std::greater<>());
    const float loud = std::accumulate(word.begin(), word.begin() + LOUD_FRAMES, 0.0f) / LOUD_FRAMES;
    const auto fifth = all.begin() + _count / 5;
    std::nth_element(all.begin(), fifth, all.end());
    return static_cast<int>(std::lround((loud - std::max(*fifth, SILENCE_DB)) * 10));
}

void Claims::add(Claim claim)
{
    std::erase_if(_claims, [&](const Claim &old) { return claim.at_ms - old.at_ms > KEPT_MS; });
    const bool known = std::any_of(_claims.begin(), _claims.end(), [&](const Claim &old) {
        return old.device == claim.device && old.number == claim.number;
    });
    if (!known && _claims.size() < MAX_CLAIMS) {
        _claims.push_back(std::move(claim));
    }
}

static bool beats(const Claim &a, const Claim &b)
{
    return a.tenths != b.tenths ? a.tenths > b.tenths : a.device < b.device;
}

const Claim *Claims::best(const Claim &mine, int64_t from_ms, int64_t to_ms) const
{
    const Claim *best = nullptr;
    for (const Claim &claim : _claims) {
        const int64_t after = claim.at_ms - mine.at_ms;
        if (claim.word == mine.word && after >= from_ms && after <= to_ms && beats(claim, best ? *best : mine)) {
            best = &claim;
        }
    }
    return best;
}

const Claim *Claims::better(const Claim &mine) const
{
    return best(mine, -WINDOW_MS, WINDOW_MS);
}

const Claim *Claims::better_late(const Claim &mine) const
{
    return best(mine, WINDOW_MS + 1, 2 * WINDOW_MS);
}

int Claims::rivals(const Claim &mine) const
{
    return std::count_if(_claims.begin(), _claims.end(), [&](const Claim &claim) {
        return claim.word == mine.word && std::abs(claim.at_ms - mine.at_ms) <= WINDOW_MS;
    });
}

std::string plain_word(const std::string &word)
{
    std::string plain;
    for (const char c : word) {
        if (!isspace(static_cast<unsigned char>(c))) {
            plain += static_cast<char>(tolower(static_cast<unsigned char>(c)));
        } else if (!plain.empty() && plain.back() != ' ') {
            plain += ' ';
        }
    }
    if (!plain.empty() && plain.back() == ' ') {
        plain.pop_back();
    }
    return plain;
}

} // namespace voice
