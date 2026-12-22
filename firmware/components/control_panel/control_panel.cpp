#include "control_panel.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include "app_fonts.hpp"
#include "bt_service.h"
#include "glass.hpp"
#include "haptic_service.h"
#include "dial_service.h"
#include "level_ring.hpp"
#include "os_config.hpp"
#include "pull.hpp"
#include "round_ui.hpp"
#include "voice.hpp"
#include "wifi_service.h"

using namespace esp_brookesia::apps;

namespace control_panel {

static constexpr int SCREEN = round_ui::SCREEN;
static constexpr int EDGE_WIDTH = 260;
static constexpr int CLOSE_AT = 60;                         // Pushed up this far, it closes
static constexpr int DRAG = 12;                             // Less is a tap
static constexpr int FLICK = 5;                             // Pixels since the last reading
static constexpr uint32_t SLIDE_MS = 180, REFRESH_MS = 250;
static constexpr int TILE = 92;
static constexpr uint32_t COLOR_BACK = 0x0E0F14, COLOR_STATE = 0xC4C8D2;
static constexpr int PIXELS_PER_PERCENT = 3;                // Swiping over the volume or brightness
static constexpr int HANDLE_HEIGHT = 56;
static constexpr const char *MICROPHONE = "microphone";     // In os_config

struct Tile {
    lv_obj_t *button, *state;
};

static const char *(*s_busy)();
static lv_obj_t *s_edge, *s_panel, *s_glass;
// Only one of these shows
static lv_obj_t *s_device, *s_level, *s_app;
static lv_obj_t *s_app_page;       // What the app filled in, in s_app, while it is there
static Tile s_wifi, s_bluetooth, s_wake_word;
static lv_obj_t *s_volume, *s_brightness;       // Their labels
static lv_draw_buf_t *s_picture;
static LevelRing s_ring;
static Menu s_menu;
static lv_obj_t *s_under;           // The screen it was opened over
static Pull s_pull;
static lv_obj_t *s_apps_row;
static OpenApps s_open_apps;
static std::vector<int> s_listed;         // The ids in that row
static uint32_t s_said_busy;              // Since when it says why not, instead. 0 for not.
static bool s_open, s_dragged;
static int s_pressed_y;

static lv_point_t finger()
{
    lv_point_t point = {};
    lv_indev_get_point(lv_indev_active(), &point);
    return point;
}

static int finger_y()
{
    return finger().y;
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
    lv_obj_set_style_bg_color(tile.button, on ? lv_color_hex(color) : lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tile.button, on ? LV_OPA_COVER : LV_OPA_20, LV_PART_MAIN);
    set_text(tile.state, state);
}

static void refresh_apps();

static void refresh()
{
    refresh_apps();
    wifi_service_info_t wifi;
    wifi_service_get_info(&wifi);
    show(s_wifi, wifi.state != WIFI_SERVICE_OFF, 0x2F7BFF,
         wifi.state == WIFI_SERVICE_OFF ? "Off" : wifi.state == WIFI_SERVICE_CONNECTED ? wifi.ssid :
         wifi.state == WIFI_SERVICE_CONNECTING ? "Connecting" : "Not connected");
    const bool bluetooth = bt_service_is_enabled();
    show(s_bluetooth, bluetooth, 0x2F7BFF, bluetooth ? "On" : "Off");
    const bool microphone = voice::is_enabled();
    show(s_wake_word, microphone, 0xFF9F2E, microphone ? "On" : "Off");
    char text[8];
    snprintf(text, sizeof(text), "%d%%", LevelRing::VOLUME.get());
    set_text(s_volume, text);
    snprintf(text, sizeof(text), "%d%%", LevelRing::BRIGHTNESS.get());
    set_text(s_brightness, text);
}

static void dial_cb(int steps, void *)
{
    // On the page with the buttons it does nothing, rather than something in the app below
    if (!lv_obj_has_flag(s_level, LV_OBJ_FLAG_HIDDEN)) {
        s_ring.turn(steps);
    } else if (!lv_obj_has_flag(s_app, LV_OBJ_FLAG_HIDDEN) && s_menu.turn) {
        s_menu.turn(steps);
    }
}

static void show_page(lv_obj_t *page)
{
    for (lv_obj_t *other : {s_device, s_level, s_app}) {
        lv_obj_set_flag(other, LV_OBJ_FLAG_HIDDEN, other != page);
    }
}

// The glass stays where the screen is while the panel moves over it
static void move_to(int y)
{
    lv_obj_set_y(s_panel, y);
    lv_obj_set_y(s_glass, -y);
}

static void hide()
{
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
    s_ring.remove();
    lv_obj_clean(s_level);
    s_app_page = nullptr;
    lv_obj_clean(s_app);
    lv_obj_clean(s_apps_row);           // An app's icon may go or change while nobody looks
    lv_image_set_src(s_glass, nullptr);
    lv_obj_add_flag(s_glass, LV_OBJ_FLAG_HIDDEN);
    if (s_picture) {
        glass::free(s_picture);
        s_picture = nullptr;
    }
}

static void show_app_menu()
{
    s_app_page = round_ui::create_plain(s_app);
    lv_obj_set_size(s_app_page, SCREEN, SCREEN);
    s_menu.fill(s_app_page);
    round_ui::create_title(s_app, "Device", [](lv_event_t *) {
        buzz();
        show_page(s_device);
        // There is no way back, so the app may know now that its menu was left
        lv_obj_delete(std::exchange(s_app_page, nullptr));
    }, nullptr);
    show_page(s_app);
}

static void take_picture()
{
    lv_draw_buf_t *old = std::exchange(s_picture, glass::take(lv_screen_active()));
    lv_image_set_src(s_glass, s_picture);
    lv_obj_set_flag(s_glass, LV_OBJ_FLAG_HIDDEN, !s_picture);
    if (old) {
        glass::free(old);
    }
}

static void prepare()
{
    take_picture();
    refresh();
    if (s_menu.fill) {
        show_app_menu();
    } else {
        show_page(s_device);
    }
    lv_obj_remove_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
}

static void slide(int to)
{
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, s_panel);
    lv_anim_set_exec_cb(&anim, [](void *, int32_t y) { move_to(y); });
    lv_anim_set_values(&anim, lv_obj_get_y(s_panel), to);
    lv_anim_set_duration(&anim, SLIDE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&anim, [](lv_anim_t *) {
        if (!s_open) {
            hide();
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
    s_pull.cancel();
    if (at_once) {
        lv_anim_delete(s_panel, nullptr);
        move_to(-SCREEN);
        hide();
    } else {
        slide(-SCREEN);
    }
}

static void edge_cb(lv_event_t *e)
{
    switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
        s_pull.press(finger().x, finger().y, !s_busy || !s_busy());
        break;
    case LV_EVENT_PRESSING:
        if (s_pull.move(finger().x, finger().y)) {
            if (lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN)) {
                prepare();
            }
            lv_anim_delete(s_panel, nullptr);
            move_to(std::min(finger_y() - SCREEN, 0));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (s_pull.release(finger_y(), finger_speed())) {
            open();
        } else if (!s_open && !lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN)) {
            close();
        }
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
            move_to(std::min(finger_y() - s_pressed_y, 0));
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (s_open && s_dragged) {
            s_pressed_y - finger_y() > CLOSE_AT || finger_speed() < -FLICK ? close() : open();
        }
        break;
    case LV_EVENT_CLICKED:
        if (!s_dragged && (lv_event_get_target(e) == s_panel || lv_event_get_current_target(e) != s_panel)) {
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

static void toggle_wake_word()
{
    voice::set_enabled(!voice::is_enabled());
    os_config::set(MICROPHONE, voice::is_enabled() ? "on" : "off");
    refresh();
}

// A swipe anywhere on the page: up or to the right is more
static void level_cb(lv_event_t *e)
{
    static int s_moved;
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_moved = 0;
    } else if (lv_event_get_code(e) == LV_EVENT_PRESSING) {
        lv_point_t moved = {};
        lv_indev_get_vect(lv_indev_active(), &moved);
        s_moved += moved.x - moved.y;
        if (const int percent = s_moved / PIXELS_PER_PERCENT) {
            s_moved -= percent * PIXELS_PER_PERCENT;
            s_ring.change(percent);
        }
    }
}

template <const LevelRing::Config &CONFIG>
static void open_level()
{
    s_ring.remove();
    lv_obj_clean(s_level);
    s_ring.create(s_level, CONFIG);
    round_ui::create_title(s_level, CONFIG.caption, [](lv_event_t *) {
        buzz();
        refresh();
        show_page(s_device);
    }, nullptr);
    show_page(s_level);
}

static lv_obj_t *create_button(int width, int height, int x, int y, lv_event_cb_t cb)
{
    lv_obj_t *button = lv_button_create(s_device);
    lv_obj_set_size(button, width, height);
    lv_obj_align(button, LV_ALIGN_TOP_MID, x, y);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_20, LV_PART_MAIN);
    lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, nullptr);
    return button;
}

static lv_obj_t *create_text(const lv_font_t *font, uint32_t color, int width, int x, int y)
{
    lv_obj_t *label = round_ui::create_label(s_device, font, color);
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

// Nor a sun: a disc with eight rays
static void draw_sun(lv_obj_t *parent, int x)
{
    static constexpr struct { int size, x, y; } PARTS[] = {
        {14, 0, 0}, {4, 0, -13}, {4, 9, -9}, {4, 13, 0}, {4, 9, 9}, {4, 0, 13}, {4, -9, 9}, {4, -13, 0}, {4, -9, -9}};
    for (const auto &part : PARTS) {
        lv_obj_t *obj = round_ui::create_plain(parent);
        lv_obj_set_size(obj, part.size, part.size);
        lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(obj, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_align(obj, LV_ALIGN_CENTER, x + part.x, part.y);
    }
}

static Tile create_tile(const char *name, const char *symbol, int x, lv_event_cb_t cb)
{
    static constexpr int Y = 128;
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
    tile.state = create_text(app_fonts::get(16), COLOR_STATE, 112, x, Y + TILE + 34);
    return tile;
}

// Returns the label for its value
static lv_obj_t *create_level(const char *symbol, int x, lv_event_cb_t cb)
{
    lv_obj_t *button = create_button(138, 54, x, 62, cb);
    if (symbol) {
        lv_obj_t *icon = round_ui::create_label(button, app_fonts::built_in(26), round_ui::COLOR_TEXT);
        lv_label_set_text(icon, symbol);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 2, 0);
    } else {
        draw_sun(button, -34);
    }
    lv_obj_t *value = round_ui::create_label(button, app_fonts::get(22), round_ui::COLOR_TEXT);
    lv_label_set_text(value, "");
    lv_obj_align(value, LV_ALIGN_RIGHT_MID, -2, 0);
    return value;
}

static constexpr int APP_ICON = 64, APP_STEP = 106, APPS_Y = 286, APPS_HEIGHT = 100;
static constexpr uint32_t BUSY_MS = 2500;

// Later, as this may delete what was tapped
template <void (*ACTION)(int)>
static void tapped_app(lv_event_t *e)
{
    if (s_open && !s_dragged) {
        buzz();
        lv_async_call([](void *id) { ACTION(static_cast<int>(reinterpret_cast<intptr_t>(id))); }, lv_event_get_user_data(e));
    }
}

// What an app is doing must finish first, so say so instead of nothing. True if there is such a reason.
static bool say_busy()
{
    const char *reason = s_busy ? s_busy() : nullptr;
    if (reason) {
        lv_obj_clean(s_apps_row);
        lv_obj_t *label = round_ui::create_label(s_apps_row, app_fonts::get(16), COLOR_STATE);
        lv_label_set_text(label, reason);
        lv_obj_center(label);
        s_said_busy = std::max<uint32_t>(lv_tick_get(), 1);
    }
    return reason;
}

static void show_app(int id)
{
    if (s_open && !say_busy()) {
        close(true);
        s_open_apps.show(id);
    }
}

static void close_app(int id)
{
    if (s_open && say_busy()) {
        return;
    }
    s_open_apps.close(id);
    if (s_open) {
        if (std::exchange(s_under, lv_screen_active()) != lv_screen_active()) {
            take_picture();                 // It was the one below. The panel stays, to close more.
        }
        refresh();
    }
}

static void add_app(const OpenApp &app, int x)
{
    void *id = reinterpret_cast<void *>(static_cast<intptr_t>(app.id));
    lv_obj_t *icon = lv_image_create(s_apps_row);
    lv_obj_set_size(icon, APP_ICON, APP_ICON);
    lv_image_set_inner_align(icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_style_radius(icon, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(icon, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(icon, app.icon ? LV_OPA_TRANSP : LV_OPA_20, LV_PART_MAIN);
    if (app.icon) {
        lv_image_set_src(icon, app.icon);
    }
    lv_obj_align(icon, LV_ALIGN_TOP_MID, x, 10);
    lv_obj_add_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(icon, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(icon, tapped_app<show_app>, LV_EVENT_CLICKED, id);

    lv_obj_t *name = round_ui::create_label(s_apps_row, app_fonts::get(16), COLOR_STATE);
    lv_obj_set_size(name, APP_STEP - 6, lv_font_get_line_height(app_fonts::get(16)));
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(name, app.name);
    lv_obj_align(name, LV_ALIGN_TOP_MID, x, 10 + APP_ICON + 4);

    lv_obj_t *cross = round_ui::create_plain(s_apps_row);
    lv_obj_set_size(cross, 30, 30);
    lv_obj_set_style_radius(cross, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(cross, lv_color_hex(0x3A3D48), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(cross, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_align(cross, LV_ALIGN_TOP_MID, x + 32, 0);
    lv_obj_set_ext_click_area(cross, 8);
    lv_obj_add_flag(cross, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(cross, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(cross, tapped_app<close_app>, LV_EVENT_CLICKED, id);
    lv_obj_t *symbol = round_ui::create_label(cross, app_fonts::built_in(16), round_ui::COLOR_TEXT);
    lv_label_set_text(symbol, LV_SYMBOL_CLOSE);
    lv_obj_center(symbol);
}

static void refresh_apps()
{
    if (!s_open_apps.list) {
        return;
    }
    if (s_said_busy) {
        if (lv_tick_elaps(s_said_busy) < BUSY_MS && lv_obj_get_child_count(s_apps_row) > 0) {
            return;
        }
        s_said_busy = 0;
        lv_obj_clean(s_apps_row);
    }
    const std::vector<OpenApp> apps = s_open_apps.list();
    std::vector<int> ids;
    for (const OpenApp &app : apps) {
        ids.push_back(app.id);
    }
    if (ids == s_listed && lv_obj_get_child_count(s_apps_row) > 0) {
        return;
    }
    s_listed = ids;
    lv_obj_clean(s_apps_row);
    if (apps.empty()) {
        lv_obj_t *label = round_ui::create_label(s_apps_row, app_fonts::get(16), COLOR_STATE);
        lv_label_set_text(label, "No open apps");
        lv_obj_center(label);
    }
    const int count = static_cast<int>(apps.size());
    for (int i = 0; i < count; i++) {
        add_app(apps[i], (2 * i - count + 1) * APP_STEP / 2);
    }
}

static lv_obj_t *create_page()
{
    lv_obj_t *page = round_ui::create_plain(s_panel);
    lv_obj_set_size(page, SCREEN, SCREEN);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_CLICKABLE);
    return page;
}

void start(const char *(*busy)())
{
    s_busy = busy;
    voice::set_enabled(os_config::get(MICROPHONE) != "off");

    s_edge = round_ui::create_plain(lv_layer_top());
    lv_obj_set_size(s_edge, EDGE_WIDTH, Pull::EDGE);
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

    s_glass = lv_image_create(s_panel);
    lv_obj_set_pos(s_glass, 0, 0);
    lv_obj_remove_flag(s_glass, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_glass, LV_OBJ_FLAG_HIDDEN);
    s_device = create_page();
    lv_obj_add_flag(s_device, LV_OBJ_FLAG_EVENT_BUBBLE);        // So that a push up can start on a button
    s_level = create_page();
    lv_obj_add_flag(s_level, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_level, level_cb, LV_EVENT_ALL, nullptr);
    s_app = create_page();

    s_wifi = create_tile("Wi-Fi", LV_SYMBOL_WIFI, -126, tapped<toggle_wifi>);
    s_bluetooth = create_tile("Bluetooth", LV_SYMBOL_BLUETOOTH, 0, tapped<toggle_bluetooth>);
    s_wake_word = create_tile("Wakeword", nullptr, 126, tapped<toggle_wake_word>);

    s_volume = create_level(LevelRing::VOLUME.symbol, -78, tapped<open_level<LevelRing::VOLUME>>);
    s_brightness = create_level(nullptr, 78, tapped<open_level<LevelRing::BRIGHTNESS>>);

    s_apps_row = round_ui::create_plain(s_device);
    lv_obj_set_size(s_apps_row, SCREEN, APPS_HEIGHT);
    lv_obj_set_pos(s_apps_row, 0, APPS_Y);
    lv_obj_add_flag(s_apps_row, LV_OBJ_FLAG_EVENT_BUBBLE);

    // Above the pages: a push up from here closes the panel even where a page has other uses for swiping
    lv_obj_t *grip = round_ui::create_plain(s_panel);
    lv_obj_set_size(grip, 200, HANDLE_HEIGHT);
    lv_obj_align(grip, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(grip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(grip, panel_cb, LV_EVENT_ALL, nullptr);
    lv_obj_t *handle = round_ui::create_plain(grip);
    lv_obj_set_size(handle, 60, 5);
    lv_obj_set_style_radius(handle, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(handle, lv_color_hex(COLOR_STATE), LV_PART_MAIN);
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

void set_open_apps(const OpenApps &apps)
{
    s_open_apps = apps;
}

void set_menu(const Menu &menu)
{
    if (s_app_page) {
        close(true);            // The program that made it may be about to leave memory
    }
    s_menu = menu;
}

void close_menu()
{
    if (s_open && !lv_obj_has_flag(s_app, LV_OBJ_FLAG_HIDDEN)) {
        close();
    }
}

bool is_shown()
{
    return !lv_obj_has_flag(s_panel, LV_OBJ_FLAG_HIDDEN);
}

} // namespace control_panel
