#pragma once

#include <cstring>
#include <string>
#include <vector>
#include "bonobos.h"

// Small things that several apps draw the same way
namespace ui {

constexpr uint32_t COLOR_CONTROL = 0x2A2D38;

inline void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

inline void set_hidden(lv_obj_t *obj, bool hidden)
{
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        lv_obj_set_flag(obj, LV_OBJ_FLAG_HIDDEN, hidden);
    }
}

// One line, centered, cut off with dots
inline lv_obj_t *line(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int width, int y)
{
    lv_obj_t *label = bos_ui_label(parent, font, color);
    lv_obj_set_width(label, width);
    lv_obj_set_height(label, lv_font_get_line_height(font));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(label, "");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

// A pill, or a circle when as wide as high. Its first child is the label.
inline lv_obj_t *button(lv_obj_t *parent, int width, int height, uint32_t color, const lv_font_t *font,
                        const char *text, lv_event_cb_t tapped, void *user)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, width, height);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_t *label = bos_ui_label(btn, font, BOS_COLOR_TEXT);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(btn, tapped, LV_EVENT_CLICKED, user);
    return btn;
}

inline void set_button_text(lv_obj_t *btn, const char *text)
{
    set_text(lv_obj_get_child(btn, 0), text);
}

inline void black(lv_obj_t *screen)
{
    lv_obj_set_style_bg_color(screen, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
}

// A page over the whole screen
inline lv_obj_t *page(lv_obj_t *screen)
{
    lv_obj_t *obj = bos_ui_plain(screen);
    lv_obj_set_size(obj, BOS_SCREEN, BOS_SCREEN);
    black(obj);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);        // So taps don't reach what it covers
    return obj;
}

// Around the middle of the screen, inside the status bar and the microphone button
inline lv_obj_t *ring(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, 348, 348);
    lv_obj_align(arc, LV_ALIGN_CENTER, 0, 8);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(arc, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 12, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(COLOR_CONTROL), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_arc_set_range(arc, 0, 1000);
    return arc;
}

inline intptr_t tag(lv_event_t *e)
{
    return reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e)));
}

inline void set_tag(lv_obj_t *obj, intptr_t value)
{
    lv_obj_set_user_data(obj, reinterpret_cast<void *>(value));
}

} // namespace ui
