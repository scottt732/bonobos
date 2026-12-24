#include "HomeAssistantPage.hpp"

#include "VoicePage.hpp"
#include "assistant.hpp"
#include "ha_link.hpp"
#include "os_config.hpp"
#include "round_ui.hpp"
#include "wifi_service.h"

namespace esp_brookesia::apps {

static wifi_service_info_t network()
{
    wifi_service_info_t info = {};
    wifi_service_get_info(&info);
    return info;
}

static HomeStatus status(std::optional<bool> answers)
{
    return {
        .on = ha_link::is_enabled(),
        .network = network().state == WIFI_SERVICE_CONNECTED,
        .connected = ha_link::get(SIZE_MAX).connected,
        .answers = answers,
        .ever_answered = ha_link::actions_answered(),
    };
}

static void set_text(lv_obj_t *label, const std::string &text)
{
    if (text != lv_label_get_text(label)) {
        lv_label_set_text(label, text.c_str());
    }
    lv_obj_set_flag(label, LV_OBJ_FLAG_HIDDEN, text.empty());
}

HomeAssistantPage::HomeAssistantPage(const char *(*busy)()): _busy(busy)
{
    add(std::make_unique<VoicePage>());
}

const void *HomeAssistantPage::icon() const
{
    return LV_SYMBOL_HOME;
}

std::string HomeAssistantPage::summary() const
{
    return home_summary(status(voice::home_answers()));
}

void HomeAssistantPage::fill(lv_obj_t *column)
{
    voice::assistant_opened();          // Ask again, as they may have come from allowing it
    const round_ui::Row row = round_ui::create_switch_row(column, nullptr, "Connect", [](lv_event_t *e) {
        static_cast<HomeAssistantPage *>(lv_event_get_user_data(e))->turn(lv_obj_has_state(lv_event_get_current_target_obj(e),
                                                                                           LV_STATE_CHECKED));
    }, this);
    _switch = row.control;
    round_ui::set_switch(_switch, ha_link::is_enabled());
    _error = round_ui::create_note(column);
    lv_obj_set_style_text_color(_error, lv_color_hex(round_ui::COLOR_DANGER), LV_PART_MAIN);
    lv_obj_add_flag(_error, LV_OBJ_FLAG_HIDDEN);
    _text = round_ui::create_note(column);
}

void HomeAssistantPage::fillEnd(lv_obj_t *column)
{
    _by_hand = round_ui::create_note(column);
}

void HomeAssistantPage::turn(bool on)
{
    const char *why = on || !_busy ? nullptr : _busy();
    const char *error = why;
    if (!error && !os_config::set(KEY, on ? "on" : "off")) {
        error = "This can't be saved.";
    }
    set_text(_error, error ? error : "");
    if (error) {
        round_ui::set_switch(_switch, !on);
        return;
    }
    ha_link::enable(on);
    update();
}

void HomeAssistantPage::refresh()
{
    const HomeStatus now = status(voice::assistant().answers);
    set_text(_text, home_text(now));
    lv_obj_set_style_text_color(_text, lv_color_hex(home_needs_help(now) ? round_ui::COLOR_TEXT : round_ui::COLOR_HINT), LV_PART_MAIN);
    set_text(_by_hand, home_waits(now) ? "It goes by the name " + ha_link::name() + ". If Home Assistant can't find it, as on another "
                                         "part of the network, add the ESPHome integration there with this host and port:\n" +
                                         network().ip + "\n" + std::to_string(ha_link::PORT)
                                       : "");
    round_ui::set_enabled(row(0), now.on);
}

} // namespace esp_brookesia::apps
