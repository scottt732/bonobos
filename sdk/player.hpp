#pragma once

#include "home.hpp"
#include "ui.hpp"

// The face of a remote: a ring for the volume, which the dial turns, around play/pause and skip
namespace player {

constexpr uint32_t NOTICE_MS = 6000;
constexpr uint32_t ANSWER_MS = 5000;        // Real entities are known by then

struct Callbacks {
    lv_event_cb_t previous, play, next, left, right;
};

class Face {
public:
    void build(lv_obj_t *parent, uint32_t color, const Callbacks &tapped)
    {
        _ring = ui::ring(parent, color);
        lv_arc_set_bg_angles(_ring, 135, 45);
        title = ui::line(parent, bos_font(24), BOS_COLOR_TEXT, 250, 106);
        subtitle = ui::line(parent, bos_font_text(), 0xC5CAD6, 260, 140);
        const lv_font_t *symbols = bos_font_symbols(28);
        auto place = [](lv_obj_t *btn, int x, int y) { lv_obj_align(btn, LV_ALIGN_CENTER, x, y); };
        place(ui::button(parent, 68, 68, ui::COLOR_CONTROL, symbols, LV_SYMBOL_PREV, tapped.previous, nullptr), -100, 2);
        place(_play = ui::button(parent, 104, 104, color, bos_font_symbols(40), LV_SYMBOL_PLAY, tapped.play, nullptr), 0, 2);
        place(ui::button(parent, 68, 68, ui::COLOR_CONTROL, symbols, LV_SYMBOL_NEXT, tapped.next, nullptr), 100, 2);
        _volume = ui::line(parent, bos_font_text(), BOS_COLOR_TEXT, 200, 296);
        place(left = ui::button(parent, 60, 60, ui::COLOR_CONTROL, bos_font_symbols(24), LV_SYMBOL_MUTE, tapped.left, nullptr), -42, 126);
        place(right = ui::button(parent, 60, 60, ui::COLOR_CONTROL, bos_font_symbols(24), LV_SYMBOL_POWER, tapped.right, nullptr), 42, 126);
    }
    void forget() { _ring = title = subtitle = _play = _volume = left = right = nullptr; }

    void show(const home::Volume &volume, const char *play_symbol)
    {
        const int percent = volume.percent();
        lv_arc_set_value(_ring, percent < 0 ? 0 : percent * 10);
        lv_obj_set_style_arc_opa(_ring, volume.muted() ? LV_OPA_40 : LV_OPA_COVER, LV_PART_INDICATOR);
        if (percent < 0) {
            ui::set_text(_volume, "No volume");
        } else {
            char text[24];
            snprintf(text, sizeof(text), volume.muted() ? "Muted" : "Volume %d", percent);
            ui::set_text(_volume, text);
        }
        ui::set_button_text(_play, play_symbol);
    }

    lv_obj_t *title = nullptr, *subtitle = nullptr, *left = nullptr, *right = nullptr;

private:
    lv_obj_t *_ring = nullptr, *_play = nullptr, *_volume = nullptr;
};

// Remembers the last action, to say so if it didn't work
class Sender {
public:
    void send(uint32_t call)
    {
        _call = call;
        _waiting = true;
        _problem = nullptr;
    }
    void tick()
    {
        const bos_ha_result_t result = _waiting ? bos_ha_result(_call) : BOS_HA_WAITING;
        if (result == BOS_HA_WAITING) {
            return;
        }
        _waiting = false;
        if (result != BOS_HA_DONE) {
            _problem = result == BOS_HA_FAILED ? "That didn't work" : "The connection was lost";
            _since = lv_tick_get();
        }
    }
    const char *problem() const { return _problem && lv_tick_elaps(_since) < NOTICE_MS ? _problem : nullptr; }

private:
    uint32_t _call = 0, _since = 0;
    bool _waiting = false;
    const char *_problem = nullptr;
};

// Why a player can't be used now, or null
inline const char *unavailable(const bos_ha_state_t &now)
{
    if (!now.connected) {
        return "Not connected";
    }
    if (!now.known) {
        return now.connected_ms > ANSWER_MS ? "Not in Home Assistant" : "Connecting";
    }
    return strcmp(now.state, "unavailable") == 0 ? "Not available" : nullptr;
}

} // namespace player
