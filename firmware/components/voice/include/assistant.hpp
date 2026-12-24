#pragma once

#include <optional>
#include <string>
#include <vector>

// Which of Home Assistant's assistants answers this device, for Settings. On the LVGL task only.
namespace voice {

struct AssistantOption {
    std::string id;             // For choose_assistant()
    std::string name;
    std::string about;          // May be empty
    bool operator==(const AssistantOption &) const = default;
};

struct AssistantView {
    std::string name;           // Empty until it is known. A new choice shows at once.
    std::string chosen;         // The id of it
    std::vector<AssistantOption> options;
    bool changeable = false;
    bool changing = false;
    std::string note;           // What is in the way, for a person, or empty
    std::string error;          // Why the last change didn't happen, or empty
    // Whether Home Assistant ran the last action of this device. It stays silent if it doesn't allow them. Null until
    // that is known in this connection.
    std::optional<bool> answers;
};

// The name for a list. Asks Home Assistant once in each connection.
std::string assistant_name();
// The same, for a list that wants to tell whether Home Assistant answers
std::optional<bool> home_answers();

// For a page about it. Follows Home Assistant for as long as this is called.
AssistantView assistant();
void assistant_opened();        // The page opens
void choose_assistant(const std::string &id);

} // namespace voice
