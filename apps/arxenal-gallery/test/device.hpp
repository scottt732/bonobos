#pragma once

// A stand-in for BonobOS around the app, with a display, a finger and a clock of its own: test_app.cpp and test_turns.cpp
#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include "sim.hpp"
#include "arxenal/arxenal.hpp"
#include "bonobos.h"

constexpr int PAGES = 195;

struct bos_self {};
static struct bos_self s_self;
bos_self_t *bos_self = &s_self;
static std::map<std::string, int> settings;
static std::vector<std::string> logged;
static const char *s_font;
static void (*s_fill)(lv_obj_t *);

extern "C" {
int bos_get_int(bos_self_t *, const char *name, int otherwise) { return settings.count(name) ? settings[name] : otherwise; }
void bos_set_int(bos_self_t *, const char *name, int value) { settings[name] = value; }
void bos_log(bos_self_t *, const char *format, ...)
{
    char line[160];             // As on the device
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    logged.push_back(line);
}
const lv_font_t *bos_font(int size)
{
    static std::map<int, const lv_font_t *> fonts;
    return fonts.count(size) ? fonts[size] : fonts[size] = sim::font(size);
}
void bos_menu(bos_self_t *, void (*fill)(lv_obj_t *), void (*)(int)) { s_fill = fill; }
void bos_memory(bos_memory_t *memory) { *memory = {.free = 20000 * 1024, .free_inside = 100 * 1024, .stack_never_used = 8000}; }       // About as on the device
void bos_menu_close(bos_self_t *) {}
lv_obj_t *bos_ui_column(lv_obj_t *page) { return lv_obj_create(page); }
void bos_ui_scroll(lv_obj_t *, int) {}
lv_obj_t *bos_ui_row(lv_obj_t *column, const char *title, const char *, lv_event_cb_t tapped, void *user_data)
{
    lv_obj_t *row = lv_button_create(column);
    lv_label_set_text(lv_label_create(row), title);
    lv_obj_add_event_cb(row, tapped, LV_EVENT_CLICKED, user_data);
    return row;
}
}

// What is under the page while it is used, or nullptr
static lv_obj_t *strip()
{
    lv_obj_t *last = lv_obj_get_child(lv_screen_active(), -1);
    return last && arx::Stage::of(last) && lv_obj_get_index(last) > 0 && !lv_obj_has_flag(last, LV_OBJ_FLAG_HIDDEN) ? last : nullptr;
}
// The button that leaves, and not one of a component that has the same word on it
static arx::Component *done_button()
{
    lv_obj_t *in = strip();
    arx::Component *one = in ? arx::Component::of(lv_obj_get_child(lv_obj_get_child(in, 0), 0)) : nullptr;
    return one && one->label() == "Done" ? one : nullptr;
}
