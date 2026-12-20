#include "speech_end.hpp"

#include <algorithm>

namespace voice {

static constexpr float LOUDER_DB = 8;           // How far above the room a voice must be
static constexpr int START_FRAMES = 10;         // 0.2 s of it
static constexpr int END_FRAMES = 45;           // 0.9 s without it
static constexpr float VOICE_FADE_DB = 0.06f;   // Per frame, 3 dB a second, so one shout doesn't set the bar
static constexpr float MAX_FADE_DB = 4;         // But never down to the level of the TV

bool SpeechEnd::add(float db)
{
    _level = _frames == 0 ? db : _level + (db - _level) * 0.3f;
    if (_frames == 0 && !_room_known) {
        _room = db;
    }
    _frames++;

    if (!_talking) {
        // Falls quickly and rises slowly, so someone who talks at once is still noticed after
        // their first pause
        _room += (_level - _room) * (_level < _room ? 0.2f : 0.03f);
        _loud = _level > _room + LOUDER_DB ? _loud + 1 : std::max(0, _loud - 1);
        if (_loud >= START_FRAMES) {
            _talking = true;
            _voice = _loudest = _level;
        }
        return false;
    }

    _loudest = std::max(_loudest, _level);
    _voice = std::max({_voice - VOICE_FADE_DB, _level, _loudest - MAX_FADE_DB, _room + LOUDER_DB});
    // Halfway between the room and the voice. A loud moment on the TV only delays the end a bit.
    const bool quiet = _level < (_room + _voice) / 2;
    _quiet = quiet ? _quiet + 1 : std::max(0, _quiet - 2);
    return _quiet >= END_FRAMES;
}

} // namespace voice
