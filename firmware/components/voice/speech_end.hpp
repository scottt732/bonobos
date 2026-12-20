#pragma once

// Notices when the person at the microphone has stopped talking, even with a TV on. Other
// voices are speech too, so this goes by loudness: the person asking is closer, and louder.
// Plain C++ so it can be tested on a computer.
namespace voice {

class SpeechEnd {
public:
    static constexpr int FRAME_MS = 20;

    // Takes the loudness of the next 20 ms in decibels. True once the person has finished.
    bool add(float db);

    bool heard() const { return _talking; }     // Someone louder than the room has spoken
    float room() const { return _room; }
    float voice() const { return _voice; }

private:
    int _frames = 0;
    float _level = 0;       // Smoothed
    float _room = 0;
    float _voice = 0;
    float _loudest = 0;
    int _loud = 0;
    int _quiet = 0;
    bool _talking = false;
};

} // namespace voice
