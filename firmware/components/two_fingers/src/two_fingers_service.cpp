#include "two_fingers_service.hpp"

#include <algorithm>
#include <iterator>
#include "board_app.h"
#include "dial_service.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"

static const char *TAG = "two_fingers";

namespace {

TwoFingers s_recognizer;
two_fingers::Listener s_listener;
void *s_user;
// What was done, and for whom, until LVGL has finished reading the glass
TwoFingers::What s_what;
void *s_for;

void tell(void *)
{
    if (s_listener && s_user == s_for) {
        s_listener(s_what, s_user);
    }
}

bool watch(const esp_lcd_touch_point_data_t *points, int count)
{
    TwoFingers::Finger fingers[CONFIG_ESP_LCD_TOUCH_MAX_POINTS];
    count = std::min<int>(count, std::size(fingers));
    for (int i = 0; i < count; i++) {
        fingers[i] = {points[i].track_id, points[i].x, points[i].y};
    }
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    const TwoFingers::What what = s_recognizer.read(fingers, count, now, dial_service_rested_ms());
    if (what != TwoFingers::What::Nothing) {
        ESP_LOGI(TAG, "%s", what == TwoFingers::What::Tap ? "Tap" : what == TwoFingers::What::Left ? "Left" : "Right");
        if (s_listener) {
            s_what = what;
            s_for = s_user;
            lv_async_call(tell, nullptr);
        }
    }
    return s_recognizer.holds();
}

}

void two_fingers::start()
{
    board_touch_watch(watch);
}

void two_fingers::listen(Listener listener, void *user)
{
    s_listener = listener;
    s_user = user;
}

void two_fingers::stop_listening(void *user)
{
    if (s_user == user) {
        s_listener = nullptr;
        s_user = nullptr;
    }
}
