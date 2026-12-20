#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "bonobos.h"

// What the Home Assistant remotes share
namespace home {

inline std::string setting(const char *name, const char *otherwise)
{
    char text[160];
    bos_get_text(bos_self, name, otherwise, text, sizeof(text));
    return text;
}

class Value {
public:
    void follow(const std::string &entity) { _id = bos_ha_watch(entity.c_str()); }
    void follow(const std::string &entity, const char *attribute) { _id = bos_ha_watch_attribute(entity.c_str(), attribute); }
    std::string text() const
    {
        if (_id < 0) {
            return {};
        }
        char now[512];
        bos_ha_get_text(_id, now, sizeof(now));
        // What Home Assistant sends for an attribute without a value
        return strcmp(now, "None") == 0 ? "" : now;
    }
    bos_ha_state_t get() const
    {
        bos_ha_state_t now = {};
        if (_id >= 0) {
            bos_ha_get(_id, &now);
        }
        return now;
    }

private:
    int _id = -1;
};

inline uint32_t call(const char *action, const std::string &entity)
{
    const bos_ha_field_t field = {"entity_id", entity.c_str(), false};
    return bos_ha_call(action, &field, 1);
}

// A question and its answer. Each line is a row of fields separated by "|".
class Question {
public:
    using Rows = std::vector<std::vector<std::string>>;
    enum class State { Idle, Waiting, Done, Failed };

    void ask(const char *question) { started(bos_ha_ask(question)); }
    void ask(const char *action, const bos_ha_field_t *fields, size_t count, const char *answer)
    {
        started(bos_ha_call_and_ask(action, fields, count, answer));
    }
    void forget() { _state = State::Idle; }
    State state() const { return _state; }
    const Rows &rows() const { return _rows; }

    // True once, when the answer is there or will not come
    bool arrived()
    {
        if (_state != State::Waiting) {
            return false;
        }
        const bos_ha_result_t result = bos_ha_result(_call);
        if (result == BOS_HA_WAITING && lv_tick_elaps(_asked) < 10000) {
            return false;
        }
        _state = State::Failed;
        if (result == BOS_HA_DONE) {
            _state = State::Done;
            std::string text(bos_ha_answer(_call, nullptr, 0) + 1, '\0');
            bos_ha_answer(_call, text.data(), text.size());
            split(text.c_str());
        }
        return true;
    }

private:
    void started(uint32_t call)
    {
        _call = call;
        _asked = lv_tick_get();
        _state = State::Waiting;
        _rows.clear();
    }

    void split(const char *at)
    {
        std::vector<std::string> row(1);
        for (; *at; at++) {
            if (*at == '\n') {
                if (row.size() > 1) {
                    _rows.push_back(row);
                }
                row.assign(1, {});
            } else if (*at == '|') {
                row.emplace_back();
            } else {
                row.back() += *at;
            }
        }
        if (row.size() > 1) {
            _rows.push_back(row);
        }
    }

    State _state = State::Idle;
    uint32_t _call = 0, _asked = 0;
    Rows _rows;
};

// The volume of a player, from 0 to 100. Shows what was dialed at once and sends it a few times a second.
class Volume {
public:
    void follow(const std::string &entity)
    {
        _entity = entity;
        _level.follow(entity, "volume_level");
        _muted.follow(entity, "is_volume_muted");
        _wanted = -1;
    }
    // -1 when not known, as while the player is off
    int percent() const
    {
        if (_wanted >= 0) {
            return _wanted;
        }
        const std::string level = _level.text();
        return level.empty() || !_level.get().known ? -1 : static_cast<int>(lroundf(strtof(level.c_str(), nullptr) * 100));
    }
    bool muted() const { return _muted.text() == "True"; }
    void turn(int steps)
    {
        const int now = percent();
        if (now < 0) {
            return;
        }
        _wanted = LV_CLAMP(0, now + steps, 100);
        _turned = lv_tick_get();
        _unsent = true;
    }
    void toggle_mute()
    {
        const bos_ha_field_t fields[] = {{"entity_id", _entity.c_str(), false}, {"is_volume_muted", muted() ? "false" : "true", false}};
        bos_ha_call("media_player.volume_mute", fields, 2);
    }
    void tick()
    {
        if (_unsent && lv_tick_elaps(_sent) >= SEND_MS) {
            char level[24];
            snprintf(level, sizeof(level), "%d.%02d", _wanted / 100, _wanted % 100);
            const bos_ha_field_t fields[] = {{"entity_id", _entity.c_str(), false}, {"volume_level", level, false}};
            bos_ha_call("media_player.volume_set", fields, 2);
            _sent = lv_tick_get();
            _unsent = false;
        } else if (_wanted >= 0 && !_unsent && lv_tick_elaps(_turned) > SETTLE_MS) {
            _wanted = -1;       // From here on, what the player says
        }
    }

private:
    static constexpr uint32_t SEND_MS = 200, SETTLE_MS = 2500;

    std::string _entity;
    Value _level, _muted;
    int _wanted = -1;
    uint32_t _turned = 0, _sent = 0;
    bool _unsent = false;
};

} // namespace home
