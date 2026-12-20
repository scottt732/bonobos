#pragma once

#include <string>
#include "esp_err.h"

// Talks to Home Assistant's Assist from anywhere on the device, whichever app is open
namespace voice {

enum class State {
    Idle,
    Listening,
    Thinking,
    Speaking,
    Error,          // Shown for a moment; text says what went wrong
};

struct Status {
    State state = State::Idle;
    std::string heard;
    std::string text;       // The answer, or what went wrong
    float level = 0;        // Loudness of the microphone, 0 to 1
    bool hearing = false;   // Someone louder than the room has spoken
};

esp_err_t init();           // After the audio service, before ha_link::start()
void start();               // Listen now
void tap();                 // Done talking; or stop, if nothing was said or it is answering
Status status();

// Whether start() may listen. On unless changed.
void set_enabled(bool enabled);
bool is_enabled();

// Listening for a wake word. Only while nothing else uses the sound, and not while `busy` gives a reason:
// the screen shown while talking would cover an app that needs to stay in sight.
enum class Ear {
    Off,            // No word is in use
    Muted,
    Waiting,        // For the sound
    Listening,
};
Ear ear();
// Other devices at home that listen for wake words. The one that heard a word best answers.
int neighbors_count();
void find_neighbors();      // Once the Wi-Fi service runs, as there are no sockets before
void set_busy_check(const char *(*busy)());

// The screen shown while talking. With the LVGL lock held.
void create_ui();

} // namespace voice
