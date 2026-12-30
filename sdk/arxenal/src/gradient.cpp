#include "../gradient.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>
#include "../colour_math.hpp"

namespace arx {

namespace gradient {

static std::string trimmed(const std::string &text)
{
    const size_t from = text.find_first_not_of(' ');
    return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(' ') - from + 1);
}

// "40%" or "12.5%"
static bool place_of(const std::string &text, float &to)
{
    if (text.size() < 2 || text.size() > 8 || text.back() != '%' || text.find_first_not_of("0123456789.") != text.size() - 1 || text[0] == '.' || std::count(text.begin(), text.end(), '.') > 1) {
        return false;
    }
    const float percent = strtof(text.c_str(), nullptr);
    to = percent / 100;
    return percent <= 100;
}

bool parse(const std::string &text, std::vector<Stop> &to)
{
    std::vector<Stop> all;
    size_t placed = 0;
    for (size_t from = 0; from <= text.size();) {
        const size_t end = std::min(text.find(',', from), text.size());
        const std::string one = trimmed(text.substr(from, end - from));
        const size_t gap = one.find(' ');
        Stop stop;
        if (!colour::parse(one.substr(0, gap), stop.rgba)) {
            return false;
        }
        if (gap != std::string::npos) {
            if (!place_of(trimmed(one.substr(gap)), stop.at) || (!all.empty() && stop.at < all.back().at)) {
                return false;
            }
            placed++;
        }
        all.push_back(stop);
        from = end + 1;
    }
    if (all.size() < LEAST || all.size() > MOST || (placed && placed != all.size())) {
        return false;
    }
    for (size_t i = 0; !placed && i < all.size(); i++) {
        all[i].at = static_cast<float>(i) / static_cast<float>(all.size() - 1);
    }
    to = std::move(all);
    return true;
}

std::string text(const std::vector<Stop> &stops, bool alpha)
{
    std::string all;
    for (const Stop &one : stops) {
        const long tenths = std::lround(one.at * 1000);
        all += (all.empty() ? "" : ", ") + (alpha ? colour::rgba_text(one.rgba) : colour::rgb_text(colour::rgb_of(one.rgba))) + " " + std::to_string(tenths / 10) + (tenths % 10 ? "." + std::to_string(tenths % 10) : "") + "%";
    }
    return all;
}

uint32_t at(const std::vector<Stop> &stops, float share)
{
    if (stops.empty()) {
        return 0;
    }
    size_t next = 0;
    while (next < stops.size() && stops[next].at <= share) {
        next++;
    }
    if (next == 0 || next == stops.size()) {
        return stops[next ? next - 1 : 0].rgba;
    }
    const Stop &a = stops[next - 1], &b = stops[next];
    const float part = (share - a.at) / (b.at - a.at);
    uint32_t all = 0;
    for (const int shift : {24, 16, 8, 0}) {
        const float from = static_cast<float>(a.rgba >> shift & 255), to = static_cast<float>(b.rgba >> shift & 255);
        all |= static_cast<uint32_t>(std::lround(from + (to - from) * part)) << shift;
    }
    return all;
}

Stop between(const std::vector<Stop> &stops)
{
    float widest = -1, middle = 0.5f;
    for (size_t i = 0; i <= stops.size(); i++) {            // Also before the first and after the last
        const float from = i ? stops[i - 1].at : 0, to = i < stops.size() ? stops[i].at : 1;
        if (to - from > widest + 1e-6f) {
            widest = to - from;
            middle = (from + to) / 2;
        }
    }
    middle = static_cast<float>(std::lround(middle * 100)) / 100;
    return {middle, at(stops, middle)};
}

} // namespace gradient

} // namespace arx
