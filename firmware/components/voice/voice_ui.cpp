#include "voice.hpp"

#include <cstring>
#include "app_fonts.hpp"
#include "board_app.h"
#include "lvgl.h"

namespace voice {

static constexpr uint32_t PERIOD_MS = 40;
static constexpr int ORB = 110;
static constexpr int ORB_GROWTH = 70;           // At full loudness

static lv_obj_t *s_screen;
static lv_obj_t *s_orb;
static lv_obj_t *s_title;
static lv_obj_t *s_heard;
static lv_obj_t *s_text;
static float s_size;

static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void set_hidden(lv_obj_t *obj, bool hidden)
{
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        lv_obj_set_flag(obj, LV_OBJ_FLAG_HIDDEN, hidden);
    }
}

static lv_obj_t *create_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int width, int y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_label_set_text(label, "");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

static void refresh(lv_timer_t *)
{
    const Status now = status();
    set_hidden(s_screen, now.state == State::Idle);
    if (now.state == State::Idle) {
        return;
    }

    const char *title = "";
    uint32_t color = 0x1E90E8;
    // A slow pulse while there is no voice to follow
    const float pulse = lv_trigo_sin(static_cast<int16_t>(lv_tick_get() / 4 % 360)) / 32768.0f * 0.5f + 0.5f;
    float size = pulse * 0.3f;
    switch (now.state) {
    case State::Listening:
        title = "Listening";
        size = now.level;
        break;
    case State::Thinking:
        title = "Thinking";
        color = 0x8B6FE8;
        break;
    case State::Speaking:
        title = "Tap to stop";
        color = 0x2FB98A;
        size = pulse * 0.6f;
        break;
    case State::Error:
        title = "Sorry";
        color = 0x6B7A86;
        size = 0;
        break;
    case State::Idle:
        break;
    }
    s_size += (size - s_size) * 0.35f;
    const int pixels = ORB + static_cast<int>(s_size * ORB_GROWTH);
    lv_obj_set_size(s_orb, pixels, pixels);
    lv_obj_align(s_orb, LV_ALIGN_TOP_MID, 0, 140 - pixels / 2);
    lv_obj_set_style_bg_color(s_orb, lv_color_hex(color), LV_PART_MAIN);
    set_text(s_title, title);
    set_text(s_heard, now.heard.c_str());
    set_text(s_text, now.state == State::Listening && now.hearing ? "Tap when you're done" : now.text.c_str());
}

void create_ui()
{
    // Over every app
    s_screen = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_screen);
    lv_obj_set_size(s_screen, BOARD_LCD_H_RES, BOARD_LCD_V_RES);
    lv_obj_remove_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_screen, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(s_screen, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_event_cb(s_screen, [](lv_event_t *) { tap(); }, LV_EVENT_CLICKED, nullptr);

    s_orb = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_orb);
    lv_obj_remove_flag(s_orb, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(s_orb, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_orb, LV_OPA_COVER, LV_PART_MAIN);

    s_title = create_label(s_screen, app_fonts::get(24), 0xFFFFFF, 300, 238);
    s_heard = create_label(s_screen, app_fonts::text(), 0x8E929E, 360, 276);
    lv_obj_set_height(s_heard, lv_font_get_line_height(app_fonts::text()));
    s_text = create_label(s_screen, app_fonts::text(), 0xFFFFFF, 330, 310);
    lv_obj_set_height(s_text, 3 * lv_font_get_line_height(app_fonts::text()));

    lv_timer_create(refresh, PERIOD_MS, nullptr);
}

} // namespace voice
