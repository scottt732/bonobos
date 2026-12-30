#pragma once

#include <cstdlib>

// Tells a pull from the top edge from other touches that begin near it. Knows nothing of LVGL, so its test runs on a
// computer.
class Pull {
public:
    static constexpr int EDGE = 46;         // It begins above this, where a page has nothing to press yet. A finger that comes from outside does.
    static constexpr int DRAG = 20;         // Less is no movement yet
    static constexpr int OPEN = 50;         // Pulled this far, the panel opens when let go. As far as the swipe up from the bottom
    static constexpr int QUICK = 5;         // Or any pull, if it was still moving down this quickly: pixels between two readings

    void press(int x, int y, bool allowed)
    {
        _x = x;
        _y = _last = y;
        _speed = 0;
        _state = allowed ? State::Maybe : State::No;
    }

    // True while the panel should follow the finger. Once it went sideways, this touch is no pull anymore.
    bool move(int x, int y)
    {
        const int across = std::abs(x - _x), down = y - _y;
        _speed = y - _last;
        _last = y;
        if (_state == State::Maybe && (across > DRAG || down > DRAG)) {
            _state = down > DRAG && down > across ? State::Yes : State::No;
        }
        return _state == State::Yes;
    }

    // True if the panel should open. It goes by where the finger was seen last and how it moved then: once this is a pull,
    // the panel takes a picture of the screen, and a quick finger is gone before the next reading. One that is on its way back
    // up has changed its mind.
    bool release()
    {
        const bool pulled = _state == State::Yes;
        _state = State::No;
        return pulled && (_speed > QUICK || (_last - _y > OPEN && _speed >= -QUICK));
    }

    void cancel() { _state = State::No; }

private:
    enum class State { No, Maybe, Yes };
    State _state = State::No;
    int _x = 0, _y = 0, _last = 0, _speed = 0;
};
