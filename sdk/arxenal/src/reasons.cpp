#include "../reasons.hpp"

#include <utility>

namespace arx {

// The only place that has these words. They stand across from a label, so they are short
Constants<ReasonWords> all_reasons()
{
    static constexpr ReasonWords all[] = {
        {"required", "Required"},
        {"incomplete", "Not complete"},
        {"not_known", "Not known"},
        {"not_valid", "Not valid"},
        {"not_right", "Not right"},
        {"not_text", "Has signs that don't fit"},
        {"too_long", "Too long"},
        {"not_ipv4", "Not an IPv4 address"},
        {"not_private", "Not private"},
        {"not_for_a_device", "Not for a device"},
        {"broadcast", "Broadcast"},
        {"network_itself", "The network itself"},
        {"not_ipv6", "Not an IPv6 address"},
        {"not_a_prefix", "Not a prefix length"},
        {"not_a_mask", "Not a subnet mask"},
        {"not_a_network", "Not a network"},
        {"not_a_port", "Not a port"},
        {"not_a_mac", "Not a MAC address"},
        {"not_a_host", "Not a host"},
        {"not_a_code", "Not such a code"},
        {"not_hex", "Not hex digits"},
        {"wrong_length", "Not as many bytes"},
        {"wrong_separators", "Separators don't fit"},
        {"not_a_color", "Not a colour"},
        {"not_a_gradient", "Not a gradient"},
        {"no_alpha_here", "Can't be transparent"},
        {"not_a_percentage", "Not 0 to 100"},
        {"not_there", "Not one of these"},
        {"already_there", "Already there"},
        {"too_many", "No more fit"},
        {"locked", "Too many tries"},
        {"not_a_date", "Not a date"},
        {"not_a_time", "Not a time"},
        {"not_a_range", "Not from one date until another"},
        {"too_early", "Too early"},
        {"too_late", "Too late"},
        {"ends_before_it_begins", "Ends before it begins"},
        {"not_a_duration", "Not a length of time"},
        {"too_short", "Too short"},
        {"not_a_note", "Not a note"},
        {"too_low", "Too low"},
        {"too_high", "Too high"},
        {"changed_elsewhere", "Is {now} now"},
        {"changed_elsewhere_unsaid", "Is another one now"},
        {"another_by_now", "There is another one by now"},
        // What came to nothing
        {"hold_longer", "Hold until it is full"},
        {"slide_further", "Slide it all the way"},
        {"read_it_first", "Read to the end first"},
    };
    return all;
}

static std::function<std::string(const std::string &)> &other_words()
{
    static std::function<std::string(const std::string &)> words;
    return words;
}

void set_reason_words(std::function<std::string(const std::string &id)> words)
{
    other_words() = std::move(words);
}

std::string reason_words(const std::string &id)
{
    if (other_words()) {
        std::string words = other_words()(id);
        if (!words.empty()) {
            return words;
        }
    }
    for (const ReasonWords &one : all_reasons()) {
        if (id == one.id) {
            return one.words;
        }
    }
    return id == "not_valid" ? std::string() : reason_words("not_valid");
}

Reason because(const std::string &id)
{
    return {id, reason_words(id)};
}

} // namespace arx
