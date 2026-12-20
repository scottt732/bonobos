#include "control_panel.hpp"

#include <algorithm>
#include <cstring>
#include "app_fonts.hpp"
#include "bt_service.h"
#include "haptic_service.h"
#include "dial_service.h"
#include "os_config.hpp"
#include "round_ui.hpp"
#include "voice.hpp"
#include "wifi_service.h"

using namespace esp_brookesia::apps;

namespace control_panel {

static constexpr int SCREEN = round_ui::SCREEN;
static constexpr int EDGE_WIDTH = 260, EDGE_HEIGHT = round_ui::STATUS_BAR_HEIGHT;     // Above everything apps have
static constexpr int OPEN_AT = 110;                         // Pulled this far, it opens by itself
static constexpr int CLOSE_AT = 60;                         // Pushed up this far, it closes
static constexpr int DRAG = 12;                             // Less is a tap
static constexpr int FLICK = 5;                             // Pixels since the last reading
static constexpr uint32_t SLIDE_MS = 180, REFRESH_MS = 250;
static constexpr int TILE = 92;
static constexpr uint32_t COLOR_BACK = 0x0E0F14, COLOR_OFF = 0x2A2C36;
static constexpr const char *MICROPHONE = "microphone";     // In os_config

struct Tile {
    lv_obj_t *button, *state;
};

static const char *(*s_busy)();
static lv_obj_t *s_edge, *s_panel, *s_ask;
static Tile s_wifi, s_bluetooth, s_microphone;
static lv_obj_t *s_under;           // The screen it was opened over
static bool s_open, s_pulling, s_dragged;
static int s_pressed_y;

static int finger_y()
{
    lv_point_t point = {};
    lv_indev_get_point(lv_indev_active(), &point);
    return point.y;
}

static int finger_speed()
{
    lv_point_t moved = {};
    lv_indev_get_vect(lv_indev_active(), &moved);
    return moved.y;
}

static void buzz()
{
    static constexpr uint16_t BUZZ[] = {30};
    haptic_play(BUZZ, 1);
}

static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void show(const Tile &tile, bool on, uint32_t color, const char *state)
{
    lv_obj_set_style_bg_color(tile.button, lv_color_hex(on ? color : COLOR_OFF), LV_PART_MAIN);
    set_text(tile.state, state);
}

static void refresh()
{
    wifi_service_info_t wifi;
    wifi_service_get_info(&wifi);
    show(s_wifi, wifi.state != WIFI_SERVICE_OFF, 0x2F7BFF,
         wifi.state == WIFI_SERVICE_OFF ? "Off" : wifi.state == WIFI_SERVICE_CONNECTED ? wifi.ssid :
         wifi.state == WIFI_SERVICE_CONNECTING ? "Connecting" : "Not connected");
    const bool bluetooth = bt_service_is_enabled();
    show(s_bluetooth, bluetooth, 0x2F7BFF, bluetooth ? "On" : "Off");
    const bool microphone = voice::is_enabled();
    show(s_microphone, microphone, 0xFF9F2E, microphone ? "On" : "Off");
    lv_obj_set_style_opa(s_ask, microphone ? LV_OPA_COVER : LV_OPA_40, LV_PART_MAIN);
}

static void dial_cb(int, void *)
{
    // The dial does nothing here, rather than something in the app below
}

static void slide(int to)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_panel);
    lv_anim_set_exec_cb(&anim, [](void *panel, int32_t y) { lv_obj_set_y(static_cast<lv_obj_t *>(panel), y); });
    lv_anim_set_values(&anim, lv_obj_get_y(s_panel), to);
    lv_anim_set_duration(&anim, SLIDE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&anim, [](lv_anim_t *) {
        if (!s_open) {
            lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
        }
    });
    lv_anim_start(&anim);
}

static void open()
{
    if (!s_open) {
        s_open = true;
        s_under = lv_screen_active();
        dial_service_attach(dial_cb, nullptr);
    }
    slide(0);
}

static void close(bool at_once = false)
{
    if (s_open) {
        s_open = false;
        dial_service_detach(dial_cb, nullptr);
    }
    s_pulling = false;
    if (at_once) {
        lv_anim_delete(s_panel, nullptr);
        lv_obj_set_y(s_panel, -SCREEN);
        lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
    } else {
        slide(-SCREEN);
    }
}

static void edge_cb(lv_event_t *e)
{
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        s_pulling = !s_busy || !s_busy();
        s_pressed_y = finger_y();
        break;
    case LV_EVENT_PRESSING:
        if (s_pulling && finger_y() - s_pressed_y > DRAG) {
            if (lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN)) {
                refresh();
                lv_obj_remove_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
            }
            lv_anim_delete(s_panel, nullptr);
            lv_obj_set_y(s_panel, std::min(finger_y() - SCREEN, 0));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (s_pulling && !lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN)) {
            finger_y() > OPEN_AT || finger_speed() > FLICK ? open() : close();
        }
        s_pulling = false;
        break;
    default:
        break;
    }
}

// Also gets what happens on the buttons, so that a push up can start anywhere
static void panel_cb(lv_event_t *e)
{
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        s_pressed_y = finger_y();
        s_dragged = false;
        break;
    case LV_EVENT_PRESSING:
        if (s_open && (s_dragged || s_pressed_y - finger_y() > DRAG)) {
            s_dragged = true;
            lv_anim_delete(s_panel, nullptr);
            lv_obj_set_y(s_panel, std::min(finger_y() - s_pressed_y, 0));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (s_open && s_dragged) {
            s_pressed_y - finger_y() > CLOSE_AT || finger_speed() < -FLICK ? close() : open();
        }
        break;
    case LV_EVENT_CLICKED:
        if (!s_dragged && lv_event_get_target(e) == s_panel) {
            close();
        }
        break;
    default:
        break;
    }
}

template <void (*ACTION)()>
static void tapped(lv_event_t *)
{
    if (s_open && !s_dragged) {
        buzz();
        ACTION();
    }
}

static void toggle_wifi()
{
    wifi_service_info_t wifi;
    wifi_service_get_info(&wifi);
    wifi_service_set_enabled(wifi.state == WIFI_SERVICE_OFF);
    refresh();
}

static void toggle_bluetooth()
{
    bt_service_set_enabled(!bt_service_is_enabled());
    refresh();
}

static void toggle_microphone()
{
    voice::set_enabled(!voice::is_enabled());
    os_config::set(MICROPHONE, voice::is_enabled() ? "on" : "off");
    refresh();
}

static void ask()
{
    if (!voice::is_enabled()) {
        return;
    }
    close(true);
    voice::start();
}

static lv_obj_t *create_button(int width, int height, int x, int y, lv_event_cb_t cb)
{
    lv_obj_t *button = lv_button_create(s_panel);
    lv_obj_set_size(button, width, height);
    lv_obj_align(button, LV_ALIGN_TOP_MID, x, y);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_OFF), LV_PART_MAIN);
    lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, nullptr);
    return button;
}

static lv_obj_t *create_text(const lv_font_t *font, uint32_t color, int width, int x, int y)
{
    lv_obj_t *label = round_ui::create_label(s_panel, font, color);
    lv_obj_set_size(label, width, lv_font_get_line_height(font));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(label, "");
    lv_obj_align(label, LV_ALIGN_TOP_MID, x, y);
    return label;
}

// The symbol font has no microphone, so draw one: a capsule on a stand
static void draw_microphone(lv_obj_t *parent, int x)
{
    static constexpr struct { int width, height, y; } PARTS[] = {{12, 22, -6}, {3, 9, 10}, {19, 3, 15}};
    for (const auto &part : PARTS) {
        lv_obj_t *obj = round_ui::create_plain(parent);
        lv_obj_set_size(obj, part.width, part.height);
        lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(obj, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_align(obj, LV_ALIGN_CENTER, x, part.y);
    }
}

static Tile create_tile(const char *name, const char *symbol, int x, lv_event_cb_t cb)
{
    static constexpr int Y = 122;
    Tile tile;
    tile.button = create_button(TILE, TILE, x, Y, cb);
    if (symbol) {
        lv_obj_t *label = round_ui::create_label(tile.button, app_fonts::built_in(32), round_ui::COLOR_TEXT);
        lv_label_set_text(label, symbol);
        lv_obj_center(label);
    } else {
        draw_microphone(tile.button, 0);
    }
    lv_label_set_text(create_text(app_fonts::text(), round_ui::COLOR_TEXT, 116, x, Y + TILE + 8), name);
    tile.state = create_text(app_fonts::get(16), round_ui::COLOR_HINT, 112, x, Y + TILE + 34);
    return tile;
}

void start(const char *(*busy)())
{
    s_busy = busy;
    voice::set_enabled(os_config::get(MICROPHONE) != "off");

    s_edge = round_ui::create_plain(lv_layer_top());
    lv_obj_set_size(s_edge, EDGE_WIDTH, EDGE_HEIGHT);
    lv_obj_align(s_edge, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(s_edge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_edge, edge_cb, LV_EVENT_ALL, nullptr);

    s_panel = round_ui::create_plain(lv_layer_top());
    lv_obj_set_size(s_panel, SCREEN, SCREEN);
    lv_obj_set_pos(s_panel, 0, -SCREEN);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(COLOR_BACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_panel, panel_cb, LV_EVENT_ALL, nullptr);

    s_wifi = create_tile("Wi-Fi", LV_SYMBOL_WIFI, -126, tapped<toggle_wifi>);
    s_bluetooth = create_tile("Bluetooth", LV_SYMBOL_BLUETOOTH, 0, tapped<toggle_bluetooth>);
    s_microphone = create_tile("Mic", nullptr, 126, tapped<toggle_microphone>);

    s_ask = create_button(190, 64, 0, 306, tapped<ask>);
    draw_microphone(s_ask, -34);
    lv_obj_t *label = round_ui::create_label(s_ask, app_fonts::get(24), round_ui::COLOR_TEXT);
    lv_label_set_text(label, "Ask");
    lv_obj_align(label, LV_ALIGN_CENTER, 14, 0);

    lv_obj_t *handle = round_ui::create_plain(s_panel);
    lv_obj_set_size(handle, 60, 5);
    lv_obj_set_style_radius(handle, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(handle, lv_color_hex(0x5A5E6B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_align(handle, LV_ALIGN_BOTTOM_MID, 0, -26);

    lv_timer_create([](lv_timer_t *) {
        if (!s_open) {
            return;
        }
        if (lv_screen_active() != s_under) {
            close(true);        // A timer or the doorbell came to the front
        } else {
            refresh();
        }
    }, REFRESH_MS, nullptr);
}

void set_hidden(bool hidden)
{
    if (hidden == lv_obj_has_flag(s_edge, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    lv_obj_set_flag(s_edge, LV_OBJ_FLAG_HIDDEN, hidden);
    if (hidden) {
        close(true);
    }
}

} // namespace control_panel
