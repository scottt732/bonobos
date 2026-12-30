#include "../clocks.hpp"

#include <vector>

namespace arx {

namespace clocks {

bool parse(const std::string &text, Time &to)
{
    std::vector<std::string> parts = {""};
    for (const char letter : text) {
        if (letter == ':') {
            parts.emplace_back();
        } else if (letter >= '0' && letter <= '9' && parts.back().size() < 2) {
            parts.back() += letter;
        } else {
            return false;
        }
    }
    if (parts.size() < 2 || parts.size() > 3 || parts[0].empty()) {
        return false;
    }
    for (size_t i = 1; i < parts.size(); i++) {
        if (parts[i].size() != 2) {
            return false;
        }
    }
    const auto number = [](const std::string &digits) { return digits.size() < 2 ? digits[0] - '0' : (digits[0] - '0') * 10 + digits[1] - '0'; };
    const Time found = {number(parts[0]), number(parts[1]), parts.size() == 3 ? number(parts[2]) : -1};
    if (found.hour > 23 || found.minute > 59 || found.second > 59) {
        return false;
    }
    to = found;
    return true;
}

int hour_of_twelve(int hour)
{
    return hour % 12 ? hour % 12 : 12;
}

Hands hands_of(const Time &time)
{
    const float second = time.second < 0 ? 0 : static_cast<float>(time.second), minute = static_cast<float>(time.minute) + second / 60;
    return {(static_cast<float>(time.hour % 12) + minute / 60) * 30, minute * 6, second * 6};
}

} // namespace clocks

} // namespace arx
