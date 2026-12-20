#include "level_ring.hpp"

#include <algorithm>
#include "app_fonts.hpp"
#include "audio_service.h"
#include "round_ui.hpp"

using namespace esp_brookesia::apps;

static constexpr int ARC_SIZE = 384;
static constexpr int ARC_WIDTH = 18;
// Clockwise from 3 o'clock; the gap at the top leaves room for the title
static constexpr int ARC_START = 310;
static constexpr int ARC_END = 230;
static constexpr int DIAL_STEP = 5;
static constexpr uint32_t FOLLOW_MS = 300;

const LevelRing::Config LevelRing::VOLUME = {
    .symbol = LV_SYMBOL_VOLUME_MAX,
    .caption = "Volume",
    .min = 0,
    .get = audio_service_get_volume,
    .set = [](int percent) { audio_service_set_volume(percent); },
    .follow = true,         // The music apps, the dial in them and a connected phone change it too
};

const LevelRing::Config LevelRing::BRIGHTNESS = {
    .symbol = LV_SYMBOL_IMAGE,
    .caption = "Brightness",
    .min = 20,              // Darker than this the screen is hard to find again
    .get = board_display_brightness_get,
    .set = [](int percent) { board_display_brightness_set(percent); },
    .follow = false,
};

LevelRing::~LevelRing()
{
    remove();
}

void LevelRing::create(lv_obj_t *parent, const Config &config)
{
    remove();
    _config = &config;
    _arc = lv_arc_create(parent);
    lv_obj_set_size(_arc, ARC_SIZE, ARC_SIZE);
    lv_obj_center(_arc);
    lv_arc_set_bg_angles(_arc, ARC_START, ARC_END);
    lv_arc_set_range(_arc, config.min, 100);
    lv_obj_set_style_arc_width(_arc, ARC_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(_arc, ARC_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(_arc, lv_color_hex(0x2A2B35), LV_PART_MAIN);
    lv_obj_set_style_arc_color(_arc, lv_color_hex(round_ui::COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(_arc, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_pad_all(_arc, 4, LV_PART_KNOB);
    lv_obj_add_event_cb(_arc, [](lv_event_t *e) {
        LevelRing *ring = static_cast<LevelRing *>(lv_event_get_user_data(e));
        ring->apply(lv_arc_get_value(ring->_arc), false);
    }, LV_EVENT_VALUE_CHANGED, this);
    // Only the ring takes touches, not the square around it
    lv_obj_add_flag(_arc, LV_OBJ_FLAG_ADV_HITTEST);

    // Straight on the parent: a scaled label draws past its own size, which a container would clip
    lv_obj_t *symbol = round_ui::create_label(parent, app_fonts::get(36), round_ui::COLOR_ACCENT);
    lv_label_set_text(symbol, config.symbol);
    lv_obj_align(symbol, LV_ALIGN_CENTER, 0, -72);
    _value = round_ui::create_label(parent, app_fonts::get(44), round_ui::COLOR_TEXT);
    // Scaled up to read from a distance, like the other big numbers on this screen
    lv_obj_set_style_transform_scale(_value, 360, LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_x(_value, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(_value, lv_pct(50), LV_PART_MAIN);
    lv_obj_align(_value, LV_ALIGN_CENTER, 0, 4);
    lv_obj_t *caption = round_ui::create_label(parent, app_fonts::get(20), 0xC4C8D2);
    lv_label_set_text(caption, config.caption);
    lv_obj_align(caption, LV_ALIGN_CENTER, 0, 74);

    const int value = std::clamp(config.get(), config.min, 100);
    lv_arc_set_value(_arc, value);
    lv_label_set_text_fmt(_value, "%d%%", value);
    if (config.follow) {
        _timer = lv_timer_create([](lv_timer_t *timer) {
            static_cast<LevelRing *>(lv_timer_get_user_data(timer))->follow();
        }, FOLLOW_MS, this);
    }
}

void LevelRing::remove()
{
    if (_timer) {
        lv_timer_delete(_timer);
    }
    _timer = nullptr;
    _arc = _value = nullptr;
}

void LevelRing::turn(int steps)
{
    change(steps * DIAL_STEP);
}

void LevelRing::change(int percent)
{
    if (_arc) {
        apply(lv_arc_get_value(_arc) + percent, true);
    }
}

void LevelRing::apply(int percent, bool move_arc)
{
    percent = std::clamp(percent, _config->min, 100);
    if (move_arc) {
        lv_arc_set_value(_arc, percent);
    }
    _config->set(percent);
    lv_label_set_text_fmt(_value, "%d%%", percent);
}

void LevelRing::follow()
{
    if (!_arc || lv_obj_has_state(_arc, LV_STATE_PRESSED)) {
        return;
    }
    const int value = std::clamp(_config->get(), _config->min, 100);
    if (value != lv_arc_get_value(_arc)) {
        lv_arc_set_value(_arc, value);
        lv_label_set_text_fmt(_value, "%d%%", value);
    }
}
