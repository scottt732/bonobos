#pragma once

#include <cstdlib>

// Tells a pull from the top edge from other touches that begin near it. Knows nothing of LVGL, so its test runs on a
// computer.
class Pull {
public:
    static constexpr int EDGE = 36;         // It begins above this. A finger that comes from outside does.
    static constexpr int DRAG = 20;         // Less is no movement yet
    static constexpr int OPEN = 130;        // Pulled this far, the panel opens when let go
    static constexpr int FLICK = 60;        // Or this far, if still moving down quickly
    static constexpr int QUICK = 5;         // Pixels since the last reading

    void press(int x, int y, bool allowed)
    {
        _x = x;
        _y = y;
        _state = allowed ? State::Maybe : State::No;
    }

    // True while the panel should follow the finger. Once it went sideways, this touch is no pull anymore.
    bool move(int x, int y)
    {
        const int across = std::abs(x - _x), down = y - _y;
        if (_state == State::Maybe && (across > DRAG || down > DRAG)) {
            _state = down > DRAG && down >= 2 * across ? State::Yes : State::No;
        }
        return _state == State::Yes;
    }

    // True if the panel should open
    bool release(int y, int speed)
    {
        const bool pulled = _state == State::Yes;
        _state = State::No;
        return pulled && (y - _y > OPEN || (y - _y > FLICK && speed > QUICK));
    }

    void cancel() { _state = State::No; }

private:
    enum class State { No, Maybe, Yes };
    State _state = State::No;
    int _x = 0, _y = 0;
};
