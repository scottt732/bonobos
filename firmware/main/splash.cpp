#include "splash.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "board_app.h"
#include "esp_cache.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "esp_timer.h"

// Made by brand/make_icons.py: a square, RGB565
extern const uint8_t PICTURE[] asm("_binary_splash_rgb565_start");

namespace splash {

static const char *TAG = "splash";

static constexpr int SIDE = 200, PIXEL = 2, LINE = BOARD_LCD_H_RES * PIXEL;
static constexpr int FRAME = LINE * BOARD_LCD_V_RES;
static constexpr int STEP_MS = 20, BREATH_MS = 2400, FADE_OUT_MS = 160, FADE_IN_MS = 300;
static constexpr int DARKEST = 30, BRIGHTEST = 100;

static esp_timer_handle_t s_breathing;
static lv_obj_t *s_cover;
static int64_t s_begin;
static int s_level;                 // When the fading began

static int ms_since(int64_t begin)
{
    return (esp_timer_get_time() - begin) / 1000;
}

static void breathe(void *)
{
    // From dark, so that it appears gently
    const int ms = ms_since(s_begin);
    const float wave = (1 - std::cos(ms * 2 * float(M_PI) / BREATH_MS)) / 2;
    const int darkest = ms < BREATH_MS / 2 ? 0 : DARKEST;
    board_display_brightness_set(darkest + int((BRIGHTEST - darkest) * wave));
}

void show()
{
    board_display_backlight_off();
    void *memory = nullptr;
    if (esp_lcd_dpi_panel_get_frame_buffer(board_display_get_panel_handle(), 1, &memory) != ESP_OK) {
        ESP_LOGW(TAG, "No access to the panel's memory");
        return;
    }
    auto *frame = static_cast<uint8_t *>(memory);
    memset(frame, 0, FRAME);
    const int left = (BOARD_LCD_H_RES - SIDE) / 2 * PIXEL, top = (BOARD_LCD_V_RES - SIDE) / 2;
    for (int y = 0; y < SIDE; y++) {
        memcpy(frame + (top + y) * LINE + left, PICTURE + y * SIDE * PIXEL, SIDE * PIXEL);
    }
    esp_cache_msync(frame, FRAME, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);

    s_begin = esp_timer_get_time();
    const esp_timer_create_args_t args = {.callback = breathe, .name = "splash"};
    if (esp_timer_create(&args, &s_breathing) != ESP_OK || esp_timer_start_periodic(s_breathing, STEP_MS * 1000) != ESP_OK) {
        board_display_backlight_on();
    }
}

void hand_over()
{
    static lv_image_dsc_t picture = {};
    picture.header.magic = LV_IMAGE_HEADER_MAGIC;
    picture.header.cf = LV_COLOR_FORMAT_RGB565;
    picture.header.w = picture.header.h = SIDE;
    picture.header.stride = SIDE * PIXEL;
    picture.data_size = SIDE * SIDE * PIXEL;
    picture.data = PICTURE;

    s_cover = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(s_cover);
    lv_obj_set_size(s_cover, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_cover, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_cover, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_cover, LV_OBJ_FLAG_CLICKABLE);        // Nothing below takes a touch yet
    lv_obj_center(lv_image_create(s_cover));
    lv_image_set_src(lv_obj_get_child(s_cover, 0), &picture);
}

static void fade(lv_timer_t *timer)
{
    const int ms = ms_since(s_begin);
    if (s_cover) {
        board_display_brightness_set(std::max(0, s_level - s_level * ms / FADE_OUT_MS));
        if (ms >= FADE_OUT_MS) {
            lv_obj_delete(s_cover);
            s_cover = nullptr;
            lv_refr_now(nullptr);
            s_begin = esp_timer_get_time();
        }
        return;
    }
    board_display_brightness_set(std::min(BRIGHTEST, BRIGHTEST * ms / FADE_IN_MS));
    if (ms >= FADE_IN_MS) {
        lv_timer_delete(timer);
    }
}

void finish()
{
    if (s_breathing) {
        esp_timer_stop_blocking(s_breathing, portMAX_DELAY);
        esp_timer_delete(s_breathing);
        s_breathing = nullptr;
    }
    s_level = board_display_brightness_get();
    s_begin = esp_timer_get_time();
    lv_timer_create(fade, STEP_MS, nullptr);
}

} // namespace splash
