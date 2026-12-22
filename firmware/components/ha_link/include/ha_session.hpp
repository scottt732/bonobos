#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// The part of the ESPHome native API that Home Assistant needs to adopt this device and send it
// entity states. Written from the published api.proto. No sockets here, so it can be tested on a
// computer.
namespace ha_link {

struct Identity {
    std::string name;           // Host name style, such as bonobos-a1b2c3
    std::string friendly_name;
    std::string mac;            // AA:BB:CC:DD:EE:FF
    std::string manufacturer;
    std::string model;
    bool voice = false;         // Offer a microphone and speaker to Assist
};

// Something this device tells Home Assistant about itself. Home Assistant shows these under Diagnostic. It keeps
// no long-term statistics of them, only its usual history of a few days, with a row for each change.
struct Sensor {
    std::string id;             // Must stay the same, as Home Assistant knows it by this
    std::string name;
    std::string icon;           // Such as mdi:wifi. Not needed with a device_class.
    bool number = false;
    std::string unit;           // For numbers, as the next two
    std::string device_class;
    float step = 0;             // Smaller changes are not sent
    std::string value;          // Empty while not known
};

bool worth_sending(const Sensor &sensor, const std::string &value);

// Something for Home Assistant to do, such as switch.turn_off
struct Action {
    using Fields = std::vector<std::pair<std::string, std::string>>;
    std::string name;
    Fields data;
    Fields templates;       // Like data, but Home Assistant renders the values as templates
    std::string answer;     // A template for what to send back, for actions that return something
};

struct ActionReply {
    uint32_t id = 0;
    bool success = false;
    std::string error;
    std::string data;       // JSON: {"response": ...}
};

// Steps of a voice request, numbered as in api.proto
enum class VoiceEvent : uint32_t {
    Error = 0,
    RunStart = 1,
    RunEnd = 2,
    SttStart = 3,
    SttEnd = 4,             // "text": what was heard
    IntentStart = 5,
    IntentEnd = 6,          // "conversation_id", "continue_conversation"
    TtsStart = 7,           // "text": what will be said
    TtsEnd = 8,
    SpeechStart = 11,
    SpeechEnd = 12,         // The person stopped talking
    AudioStart = 98,
    AudioEnd = 99,
};

// Called on the connection's own task, so these must not wait for anything
struct VoiceHandler {
    using Data = std::vector<std::pair<std::string, std::string>>;
    std::function<void(bool ok)> ready;             // Answer to a request to start
    std::function<void(VoiceEvent event, const Data &data)> event;
    std::function<void(const uint8_t *pcm, size_t size)> audio;     // 16 kHz, 16-bit, mono
    std::function<void()> lost;                     // Home Assistant went away
};

constexpr const char *API_VERSION_TEXT = "2026.12.1";  // ESPHome release whose protocol this follows
constexpr size_t MAX_MESSAGE = 48 * 1024;

// One connection from Home Assistant
class Session {
public:
    using StateCallback = std::function<void(size_t entity, const std::string &state)>;

    using ReplyCallback = std::function<void(const ActionReply &reply)>;

    Session(const Identity &identity, const std::vector<std::string> &entities, StateCallback on_state,
            ReplyCallback on_reply, const VoiceHandler *voice = nullptr) :
        _identity(identity), _entities(entities), _on_state(std::move(on_state)), _on_reply(std::move(on_reply)),
        _voice(voice) {}

    // What this device tells about itself. They must outlive the session.
    void offer(const std::vector<Sensor> &sensors) { _sensors = &sensors; }

    // Takes bytes as they arrive and appends any answer to out. False means close the
    // connection once out has been sent.
    bool receive(const uint8_t *data, size_t size, std::string &out);

    // True once Home Assistant is sending entity states
    bool subscribed() const { return _subscribed; }

    // True once Home Assistant listens for actions. It does so even when the user has not
    // allowed them; then it never replies.
    bool takes_actions() const { return _takes_actions; }

    bool takes_voice() const { return _takes_voice; }

    // True once Home Assistant wants the values of what was offered
    bool takes_sensors() const { return _takes_sensors; }

    // "light.kitchen" for its state, or "light.kitchen#brightness" for an attribute
    static void watch(std::string &out, const std::string &entity);
    static void voice_start(std::string &out, const std::string &conversation_id);
    static void voice_abort(std::string &out);
    // An empty last piece ends the recording
    static void voice_audio(std::string &out, const void *pcm, size_t size, bool last);
    static void sensor(std::string &out, size_t index, const Sensor &sensor);
    static void ping(std::string &out);
    static void request(std::string &out, uint32_t id, const Action &action);   // id must not be 0

private:
    bool handle(uint32_t type, const char *body, size_t size, std::string &out);

    const Identity &_identity;
    const std::vector<std::string> &_entities;
    StateCallback _on_state;
    ReplyCallback _on_reply;
    const VoiceHandler *_voice;
    const std::vector<Sensor> *_sensors = nullptr;
    std::string _in;
    bool _subscribed = false;
    bool _takes_actions = false;
    bool _takes_voice = false;
    bool _takes_sensors = false;
};

} // namespace ha_link
