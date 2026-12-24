#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "esp_err.h"
#include "ha_session.hpp"

// Announces this device to Home Assistant and keeps the states it sends. Call from any task.
namespace ha_link {

constexpr uint16_t PORT = 6053;

// Call once, after Wi-Fi is set up. Home Assistant can't find or use the device before enable(true).
esp_err_t start(const std::string &friendly_name, const std::string &model);

// Whether Home Assistant may find and use this device. The connection stays up whichever app is open. Turning it off
// ends it, and actions then fail at once. What apps watch is kept for when it is on again.
void enable(bool on);
bool is_enabled();
// What Home Assistant finds this device as, such as bonobos-12ab34. Empty before start().
std::string name();

// Follows the state of a Home Assistant entity from now on; pass the result to get(). May be
// called before start().
// "light.kitchen#brightness" follows an attribute instead of the state.
size_t watch(const std::string &entity);

// Has Home Assistant show something about this device. Call before start(); pass the result to publish().
size_t add_sensor(Sensor sensor);
// Its value from now on; empty for not known. Sent if it changed by enough, also to who connects later.
void publish(size_t sensor, const std::string &value);

struct Snapshot {
    bool connected = false;
    uint32_t connected_ms = 0;      // How long states of this entity could have come
    bool known = false;             // False until Home Assistant sends this entity; it never
                                    // answers for an entity ID that does not exist
    std::string state;
};

Snapshot get(size_t entity);

enum class CallState {
    Waiting,
    Done,       // Home Assistant ran the action
    Failed,     // Home Assistant refused it, or it was never sent
    Lost,       // Sent, but the connection dropped before a reply
};

// Hands an action to the network task and returns at once. It is sent once, in order, and
// dropped if it cannot go out within a second. Returns an id for call_state(), which
// remembers the most recent calls only.
uint32_t call(Action action);
CallState call_state(uint32_t id);
// What came back for an action with an answer template, as JSON
std::string call_data(uint32_t id);
// Where Home Assistant connects from, such as 192.168.1.5, or empty
std::string address();
// What Home Assistant knows this device by, such as AA:BB:CC:DD:EE:FF. Empty before start().
std::string mac();

// True once any action has been answered. Home Assistant stays silent while the user has not
// allowed this device to perform actions.
bool actions_answered();

// Offers this device to Assist. Call before start(). The handler must outlive the connection,
// and runs on the network task, so it must not wait for anything.
void set_voice_handler(const VoiceHandler *handler);
bool voice_ready();
// Each returns false if there is nobody to send to. Audio is dropped rather than piling up.
bool voice_start(const std::string &conversation_id);
bool voice_abort();
bool voice_audio(const int16_t *pcm, size_t samples, bool last);

} // namespace ha_link
