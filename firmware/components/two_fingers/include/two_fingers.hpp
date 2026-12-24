#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

// Tells a tap or a swipe with two fingers from a hand that lies on the glass. Knows nothing of LVGL or the touch chip, so
// its test runs on a computer. Times are in milliseconds and may wrap around.
class TwoFingers {
public:
    static constexpr int SCREEN = 466;          // A circle this wide
    static constexpr int RIM = 40;              // Nearer to the rim it is the hand that holds the device
    static constexpr int STILL = 24;            // Moving less is no movement
    static constexpr int SWIPE = 60;            // Both moved this far, on average
    static constexpr uint32_t TOGETHER = 150;   // The second one comes this soon, for a tap
    static constexpr uint32_t TAP = 350;        // And all are up this soon
    static constexpr uint32_t DIAL = 300;       // Whoever turned the dial may touch the glass by accident

    enum class What { Nothing, Tap, Left, Right };
    struct Finger {
        uint8_t id;                             // Stays the same until it is lifted
        int x, y;
    };

    // Each reading of the glass, also those with no finger. since_dial: how long ago the dial moved last. Says what was
    // done once, in the reading that makes it certain.
    What read(const Finger *fingers, int count, uint32_t now, uint32_t since_dial)
    {
        if (count <= 0) {
            const bool tap = _count == 2 && !_spoiled && _still && _together && now - _begin <= TAP &&
                             dial_rests(now, since_dial);
            *this = {};
            return tap ? What::Tap : What::Nothing;
        }
        if (_count == 1 && !find(fingers, count, _at[0].id)) {
            *this = {};                         // Another finger, without a reading between the two
        }
        if (_count == 0) {
            _begin = now;
        }
        for (int i = 0; i < count; i++) {
            put(fingers[i], now);
        }
        if (_count < 2) {
            return What::Nothing;
        }
        bool lifted = false;
        for (Track &track : _at) {
            track.up = track.up || !find(fingers, count, track.id);
            lifted = lifted || track.up;
        }
        if (!dial_rests(now, since_dial)) {
            _spoiled = true;
        }
        return _spoiled || _done || lifted ? What::Nothing : swipe();
    }

    // From the moment that a second finger is down until all are up: nobody else may take this for one finger
    bool holds() const { return _count == 2; }

private:
    struct Track {
        uint8_t id;
        int from_x, from_y, x, y;
        bool up;
        bool moved() const { return std::max(std::abs(x - from_x), std::abs(y - from_y)) > STILL; }
    };

    static const Finger *find(const Finger *fingers, int count, uint8_t id)
    {
        const Finger *end = fingers + count;
        const Finger *found = std::find_if(fingers, end, [id](const Finger &f) { return f.id == id; });
        return found == end ? nullptr : found;
    }

    static bool near_rim(const Finger &f)
    {
        const int x = 2 * f.x - SCREEN, y = 2 * f.y - SCREEN, most = SCREEN - 2 * RIM;
        return x * x + y * y > most * most;
    }

    // Neither while the fingers are down nor shortly before
    bool dial_rests(uint32_t now, uint32_t since_dial) const
    {
        return since_dial >= DIAL && since_dial - DIAL >= now - _begin;
    }

    void put(const Finger &finger, uint32_t now)
    {
        for (int i = 0; i < _count; i++) {
            Track &track = _at[i];
            if (track.id == finger.id) {
                _spoiled = _spoiled || track.up; // It is back: that is a third touch
                track.x = finger.x;
                track.y = finger.y;
                _still = _still && !track.moved();
                return;
            }
        }
        if (_count == 2) {
            _spoiled = true;
            return;
        }
        _spoiled = _spoiled || near_rim(finger);
        _at[_count++] = {finger.id, finger.x, finger.y, finger.x, finger.y, false};
        if (_count == 2) {
            _together = now - _begin <= TOGETHER;
            _spoiled = _spoiled || !_still;      // The first one was already doing something
            _at[0].from_x = _at[0].x;
            _at[0].from_y = _at[0].y;
        }
    }

    What swipe()
    {
        const int a = _at[0].x - _at[0].from_x, b = _at[1].x - _at[1].from_x;
        const int down = std::abs(_at[0].y - _at[0].from_y) + std::abs(_at[1].y - _at[1].from_y);
        const bool same_way = (a > STILL && b > STILL) || (a < -STILL && b < -STILL);
        if (!same_way || std::abs(a + b) < 2 * SWIPE || std::abs(a + b) <= down) {
            return What::Nothing;
        }
        _done = true;
        return a < 0 ? What::Left : What::Right;
    }

    Track _at[2] = {};
    int _count = 0;                             // Fingers of this touch, also those that are up again
    uint32_t _begin = 0;
    bool _together = false, _still = true, _spoiled = false, _done = false;
};
