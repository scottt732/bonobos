#include "assistant_choice.hpp"

#include <algorithm>
#include <cctype>
#include <tuple>

namespace voice {

static constexpr const char *FIRST_LINE = "voice", *LAST_LINE = "end";

// The answer is lines, each with what it is in front: = entity, ~ its name, @ chosen, - option. Home Assistant removes
// spaces around an answer, and turns one that looks like a number or a list into that. The first and last line prevent both.
std::string assistant_question(const std::string &mac)
{
    std::string lower = mac;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    return std::string("{{ '") + FIRST_LINE + "' }}"
        "{%- for s in states.select if device_id(s.entity_id)"
        " and '" + lower + "' in device_attr(s.entity_id, 'connections') | string | lower -%}"
        "{{ '\\n=' ~ s.entity_id ~ '\\n~' ~ s.name ~ '\\n@' ~ s.state }}"
        "{%- for o in s.attributes.get('options', []) -%}{{ '\\n-' ~ o }}{%- endfor -%}"
        "{%- endfor -%}"
        "{{ '\\n" + LAST_LINE + "' }}";
}

// 2 for "Knob Assistant 2", and 1 for "Knob Assistant"
static int place_of(const std::string &name)
{
    size_t start = name.size();
    while (start > 0 && std::isdigit(static_cast<unsigned char>(name[start - 1]))) {
        start--;
    }
    if (start == name.size() || name.size() - start > 3 || start == 0 || name[start - 1] != ' ') {
        return 1;
    }
    return std::stoi(name.substr(start));
}

std::optional<AssistantSelect> read_assistants(const std::string &answer)
{
    struct Found: AssistantSelect {
        std::string name;
    };
    std::vector<Found> found;
    bool first = true, complete = false;
    for (size_t at = 0; at < answer.size() && !complete;) {
        const size_t end = std::min(answer.find('\n', at), answer.size());
        const std::string line = answer.substr(at, end - at);
        at = end + 1;
        if (first) {
            if (line != FIRST_LINE) {
                return std::nullopt;
            }
            first = false;
        } else if (line == LAST_LINE) {
            complete = true;
        } else if (line.empty()) {
            continue;
        } else if (line[0] == '=') {
            found.push_back({});
            found.back().entity = line.substr(1);
        } else if (found.empty()) {
            continue;
        } else if (line[0] == '~') {
            found.back().name = line.substr(1);
        } else if (line[0] == '@') {
            found.back().chosen = line.substr(1);
        } else if (line[0] == '-') {
            // Two assistants can have the same name. Home Assistant goes by the name, so only one can be chosen.
            std::vector<std::string> &options = found.back().options;
            if (std::find(options.begin(), options.end(), line.substr(1)) == options.end()) {
                options.push_back(line.substr(1));
            }
        }
    }
    if (!complete) {
        return std::nullopt;
    }
    // Other selects of this device, for wake words and for the end of speech, don't offer "preferred"
    std::erase_if(found, [](const Found &one) {
        return std::find(one.options.begin(), one.options.end(), PREFERRED) == one.options.end();
    });
    // There is one for each wake word, but Home Assistant takes the first as long as it isn't told the word that was said
    const auto it = std::min_element(found.begin(), found.end(), [](const Found &a, const Found &b) {
        return std::forward_as_tuple(place_of(a.name), a.entity) < std::forward_as_tuple(place_of(b.name), b.entity);
    });
    if (it == found.end() || place_of(it->name) != 1) {
        return AssistantSelect{};
    }
    if (std::find(it->options.begin(), it->options.end(), it->chosen) == it->options.end()) {
        it->chosen.clear();         // "unavailable" and such
    }
    return *it;
}

static bool passed(uint32_t now, uint32_t since, uint32_t ms)
{
    return now - since >= ms;
}

void AssistantChoice::opened()
{
    _error.clear();
    _ask_now = true;
}

void AssistantChoice::choose(const std::string &option)
{
    _error.clear();
    if (!_connected || !_known) {
        return;
    }
    if (std::find(_known->options.begin(), _known->options.end(), option) == _known->options.end()) {
        _error = "That assistant isn't there any more.";
        _ask_now = true;
        return;
    }
    _wanted = option;
}

bool AssistantChoice::due(uint32_t now, Interest interest) const
{
    if (interest == Interest::None) {
        return false;
    }
    if (!_asked || _ask_now) {
        return true;
    }
    if (interest == Interest::All) {
        return passed(now, *_asked, REFRESH_MS);
    }
    return _known && _known->entity.empty() && passed(now, *_asked, LOOK_AGAIN_MS);
}

// Takes what came of the call that is out
void AssistantChoice::finish(uint32_t now)
{
    std::string answer;
    Reply reply = _home.reply(_call->id, answer);
    const bool silent = reply == Reply::Waiting && passed(now, _call->made, ANSWER_MS);
    if (reply == Reply::Waiting && !silent) {
        return;
    }
    if (reply != Reply::Lost) {
        _answers = !silent;
    }
    const std::optional<std::string> option = std::move(_call->option);
    _call.reset();
    if (!option) {
        if (reply != Reply::Done) {
            _trouble = silent && !_home.ever_answered() ? Trouble::NotAllowed : Trouble::Silent;
        } else if (auto read = read_assistants(answer)) {
            _known = std::move(read);
            _trouble = Trouble::None;
        } else {
            _trouble = Trouble::Unclear;
        }
        return;
    }
    if (reply == Reply::Done && _known) {
        _known->chosen = *option;
    } else if (_wanted == option) {     // Otherwise something else was chosen since, and that is what counts
        _error = reply == Reply::Failed ? "Home Assistant didn't take the change."
                                        : "Home Assistant didn't answer, so this may not have changed.";
    }
    if (_wanted == option) {
        _wanted.reset();
    }
    _ask_now = true;                    // It may have been renamed or changed there meanwhile
}

void AssistantChoice::tick(uint32_t now, Interest interest)
{
    const bool connected = _home.connected();
    if (!connected && _connected) {
        // Someone who chose something before a long break doesn't expect it to happen after it
        _error = _wanted ? "The connection was lost, so this may not have changed." : "";
        _wanted.reset();
        _call.reset();
        _asked.reset();
        _answers.reset();
        _trouble = Trouble::None;
    }
    _connected = connected;
    if (!connected) {
        return;
    }
    if (_call) {
        finish(now);
    }
    if (_wanted && (!_call || !_call->option)) {        // The question can wait, a person shouldn't
        if (_known && _wanted != _known->chosen) {
            _call = Call{_home.choose(_known->entity, *_wanted), now, _wanted};
        } else {
            _wanted.reset();
        }
    }
    if (!_call && due(now, interest)) {
        _ask_now = false;
        _asked = now;
        _call = Call{_home.ask(assistant_question(_home.mac())), now, std::nullopt};
    }
}

static std::string name_of(const std::string &option)
{
    return option == PREFERRED ? "Preferred" : option;
}

AssistantView AssistantChoice::view() const
{
    AssistantView view;
    view.error = _error;
    view.changing = _wanted.has_value();
    view.answers = _answers;
    if (_known) {
        view.chosen = _wanted.value_or(_known->chosen);
        view.name = name_of(view.chosen);
        for (const std::string &option : _known->options) {
            view.options.push_back({option, name_of(option),
                                    option == PREFERRED ? "Home Assistant picks" : ""});
        }
    }
    if (!_connected) {
        view.note = "Not connected to Home Assistant. If this device is new, add it there under Devices & services.";
    } else if (_trouble == Trouble::NotAllowed) {
        view.note = "Home Assistant hasn't allowed this yet. There, open Devices & services > ESPHome, then this device's "
                    "options, and allow it to perform actions.";
    } else if (_trouble == Trouble::Silent) {
        view.note = "Home Assistant doesn't answer. Trying again.";
    } else if (_trouble == Trouble::Unclear) {
        view.note = "Home Assistant gave an answer that this device doesn't understand.";
    } else if (!_known) {
        view.note = "Asking Home Assistant...";
    } else if (_known->entity.empty()) {
        view.note = "Home Assistant offers no choice of assistant for this device.";
    } else if (_known->options.size() < 2) {
        view.note = "Home Assistant has no assistant yet. Add one there under Voice assistants.";
    }
    view.changeable = _connected && _known && _known->options.size() > 1;
    return view;
}

} // namespace voice
