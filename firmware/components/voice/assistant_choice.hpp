#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "assistant.hpp"

// Which of Home Assistant's assistants answers this device. Home Assistant keeps the choice, as a select entity on this
// device, so everything here is about asking for it and changing it there. Plain C++ so it can be tested on a computer.
namespace voice {

enum class Reply { Waiting, Done, Failed, Lost };

// Home Assistant, or a pretend one in the tests
class Home {
public:
    virtual ~Home() = default;
    virtual bool connected() = 0;
    virtual std::string mac() = 0;          // Of this device. Known once connected.
    virtual bool ever_answered() = 0;       // Any action. It stays silent while it doesn't allow them.
    virtual uint32_t ask(const std::string &question) = 0;          // Has it render a template
    virtual uint32_t choose(const std::string &entity, const std::string &option) = 0;
    virtual Reply reply(uint32_t call, std::string &answer) = 0;
};

struct AssistantSelect {
    std::string entity;
    std::string chosen;
    std::vector<std::string> options;
};

constexpr const char *PREFERRED = "preferred";      // What Home Assistant calls "whichever is the preferred one"

// A template for the select entities of the device with this address (AA:BB:CC:DD:EE:FF)
std::string assistant_question(const std::string &mac);
// Null if this isn't a complete answer to the question. An empty entity if there is no choice of assistants.
std::optional<AssistantSelect> read_assistants(const std::string &answer);

class AssistantChoice {
public:
    explicit AssistantChoice(Home &home): _home(home) {}

    // How much someone wants to know. A page wants changes made elsewhere too, a list only the name.
    enum class Interest { None, Name, All };

    // Call several times a second. `now` is in milliseconds and may wrap around.
    void tick(uint32_t now, Interest interest);
    void opened();                          // Someone starts to look: forget old errors and ask again
    void choose(const std::string &option);

    AssistantView view() const;

    static constexpr uint32_t ANSWER_MS = 6000;         // Longest wait for an answer
    static constexpr uint32_t REFRESH_MS = 5000;        // While someone looks at the page
    static constexpr uint32_t LOOK_AGAIN_MS = 30000;    // For the name, when there was none to find

private:
    enum class Trouble { None, NotAllowed, Silent, Unclear };

    struct Call {
        uint32_t id;
        uint32_t made;
        std::optional<std::string> option;  // Otherwise it is the question
    };

    void finish(uint32_t now);
    bool due(uint32_t now, Interest interest) const;

    Home &_home;
    std::optional<AssistantSelect> _known;
    std::optional<std::string> _wanted;     // Chosen here, and not yet in Home Assistant
    std::optional<Call> _call;
    std::optional<uint32_t> _asked;         // When, in this connection
    bool _ask_now = false;
    bool _connected = false;
    Trouble _trouble = Trouble::None;
    std::optional<bool> _answers;           // In this connection
    std::string _error;                     // About the last change
};

} // namespace voice
