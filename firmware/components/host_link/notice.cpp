#include "notice.hpp"

#include <algorithm>
#include <atomic>

#include "app_fonts.hpp"
#include "board_app.h"
#include "dial_service.h"
#include "lvgl.h"

namespace host_link::notice {

static constexpr int RING = 436;
static constexpr int RING_WIDTH = 10;
static constexpr int TEXT_WIDTH = 320;
static constexpr uint32_t ACCENT = 0x3D9BFF, DANGER = 0xFF5A5F, GOOD = 0x3CCB7F, HINT = 0x8E929E, CARD = 0x1C1D24;
static constexpr uint32_t DONE_MS = 2500, PROBLEM_MS = 60000, SERVICE_MS = 90000;

static lv_obj_t *s_screen, *s_ring, *s_big, *s_title, *s_text, *s_yes, *s_no, *s_no_label;
static lv_timer_t *s_hide;
static Kind s_kind;
static bool s_spinning;
static std::atomic<Answer> s_answer;

static void ignore_dial(int, void *) {}

static void remove()
{
    if (s_screen) {
        lv_obj_delete(s_screen);
        s_screen = nullptr;
        s_spinning = false;
        dial_service_detach(ignore_dial, nullptr);
    }
    if (s_hide) {
        lv_timer_delete(s_hide);
        s_hide = nullptr;
    }
}

static lv_obj_t *create_label(const lv_font_t *font, uint32_t color, int width)
{
    lv_obj_t *label = lv_label_create(s_screen);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    return label;
}

static lv_obj_t *create_button(const char *text, uint32_t color, lv_obj_t **label_out)
{
    lv_obj_t *button = lv_button_create(s_screen);
    lv_obj_set_size(button, 150, 56);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_style_text_font(label, app_fonts::text(), LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_white(), LV_PART_MAIN);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    if (label_out) {
        *label_out = label;
    }
    return button;
}

static void create()
{
    // Above the top layer, where voice and dialogs are
    s_screen = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(s_screen);
    lv_obj_set_size(s_screen, BOARD_LCD_H_RES, BOARD_LCD_V_RES);
    lv_obj_remove_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_screen, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, LV_PART_MAIN);

    s_ring = lv_arc_create(s_screen);
    lv_obj_set_size(s_ring, RING, RING);
    lv_obj_center(s_ring);
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_opa(s_ring, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_arc_set_bg_angles(s_ring, 0, 360);
    lv_arc_set_rotation(s_ring, 270);
    lv_arc_set_range(s_ring, 0, 100);
    for (lv_part_t part : {LV_PART_MAIN, LV_PART_INDICATOR}) {
        lv_obj_set_style_arc_width(s_ring, RING_WIDTH, part);
    }
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(CARD), LV_PART_MAIN);

    s_big = create_label(app_fonts::get(44), 0xFFFFFF, TEXT_WIDTH);
    lv_obj_align(s_big, LV_ALIGN_TOP_MID, 0, 88);
    s_title = create_label(app_fonts::get(26), 0xFFFFFF, TEXT_WIDTH);
    s_text = create_label(app_fonts::text(), HINT, TEXT_WIDTH);

    s_no = create_button("Cancel", CARD, &s_no_label);
    lv_obj_add_event_cb(s_no, [](lv_event_t *) {
        s_answer = Answer::No;
        if (s_kind == Kind::Problem) {
            remove();
        }
    }, LV_EVENT_CLICKED, nullptr);
    s_yes = create_button("Allow", ACCENT, nullptr);
    lv_obj_add_event_cb(s_yes, [](lv_event_t *) {
        s_answer = Answer::Yes;
    }, LV_EVENT_CLICKED, nullptr);
    dial_service_attach(ignore_dial, nullptr);
}

static void spin(bool on)
{
    if (on == s_spinning) {
        return;
    }
    s_spinning = on;
    auto turn = [](void *ring, int32_t angle) {
        lv_arc_set_rotation(static_cast<lv_obj_t *>(ring), angle);
    };
    if (on) {
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, s_ring);
        lv_anim_set_exec_cb(&anim, turn);
        lv_anim_set_values(&anim, 0, 360);
        lv_anim_set_duration(&anim, 1500);
        lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&anim);
    } else {
        lv_anim_delete(s_ring, turn);
        lv_arc_set_rotation(s_ring, 270);
    }
}

static void set_text(lv_obj_t *label, const std::string &text)
{
    if (text != lv_label_get_text(label)) {
        lv_label_set_text(label, text.c_str());
    }
}

void show(const View &view)
{
    board_display_lock(-1);
    const bool created = !s_screen;
    if (created) {
        create();
    }
    if (created || view.kind != s_kind) {
        s_answer = Answer::None;
    }
    s_kind = view.kind;

    const bool working = view.kind == Kind::Working;
    const uint32_t color = view.kind == Kind::Done ? GOOD : view.kind == Kind::Problem ? DANGER : ACCENT;
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(color), LV_PART_INDICATOR);
    // A moving ring would stop in a random place once the firmware does
    spin(working && view.percent < 0);
    lv_arc_set_value(s_ring, s_spinning ? 20 : working ? std::min(view.percent, 100) : 100);

    set_text(s_big, working ? (view.percent < 0 ? "" : std::to_string(std::min(view.percent, 100)) + "%") :
             view.kind == Kind::Done ? LV_SYMBOL_OK : view.kind == Kind::Problem ? LV_SYMBOL_WARNING : LV_SYMBOL_USB);
    lv_obj_set_style_text_color(s_big, lv_color_hex(working ? 0xFFFFFF : color), LV_PART_MAIN);
    // The symbols are only in the built-in font
    lv_obj_set_style_text_font(s_big, working ? app_fonts::get(44) : app_fonts::built_in(44), LV_PART_MAIN);
    set_text(s_title, view.title);
    set_text(s_text, view.text);
    lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 158);
    lv_obj_update_layout(s_title);
    lv_obj_align_to(s_text, s_title, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);

    const bool question = view.kind == Kind::Question;
    const bool no = question || view.can_stop || view.kind == Kind::Problem;
    lv_label_set_text(s_no_label, question ? "Don't" : view.kind == Kind::Problem ? "Close" : "Cancel");
    lv_obj_align(s_no, LV_ALIGN_BOTTOM_MID, question ? -82 : 0, question ? -88 : -50);
    lv_obj_align(s_yes, LV_ALIGN_BOTTOM_MID, 82, -88);
    (no ? lv_obj_remove_flag : lv_obj_add_flag)(s_no, LV_OBJ_FLAG_HIDDEN);
    (question ? lv_obj_remove_flag : lv_obj_add_flag)(s_yes, LV_OBJ_FLAG_HIDDEN);

    if (s_hide) {
        lv_timer_delete(s_hide);
        s_hide = nullptr;
    }
    const uint32_t stay = view.kind == Kind::Done ? DONE_MS : view.kind == Kind::Problem ? PROBLEM_MS :
                          view.kind == Kind::Service ? SERVICE_MS : 0;
    if (stay) {
        s_hide = lv_timer_create([](lv_timer_t *) {
            remove();
        }, stay, nullptr);
    }
    // So that a computer that stops the firmware right after this leaves all of it on the screen
    if (view.kind == Kind::Service) {
        lv_refr_now(nullptr);
    }
    board_display_unlock();
}

void hide()
{
    board_display_lock(-1);
    remove();
    board_display_unlock();
}

Answer answer()
{
    return s_answer;
}

} // namespace host_link::notice
