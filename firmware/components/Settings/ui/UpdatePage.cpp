#include "UpdatePage.hpp"

#include "esp_app_desc.h"
#include "host_link.hpp"
#include "round_ui.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 1000;

const void *UpdatePage::icon() const
{
    return LV_SYMBOL_DOWNLOAD;
}

std::string UpdatePage::summary() const
{
    return std::string("Version ") + esp_app_get_description()->version;
}

void UpdatePage::open(lv_obj_t *root)
{
    _column = round_ui::create_column(root);
    build();
    refresh();
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<UpdatePage *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
}

void UpdatePage::close()
{
    host_link::set_pairing(false);
    if (_timer) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    round_ui::dialog_close(_dialog);
    _dialog = _column = nullptr;
}

bool UpdatePage::back()
{
    if (!_dialog) {
        return false;
    }
    round_ui::dialog_close(_dialog);
    _dialog = nullptr;
    return true;
}

void UpdatePage::pause()
{
    host_link::set_pairing(false);
}

void UpdatePage::dial(int steps)
{
    if (!_dialog) {
        round_ui::scroll_column(_column, steps);
    }
}

void UpdatePage::refresh()
{
    host_link::set_pairing(lv_obj_is_visible(_column));
    if (host_link::computers().size() != _shown) {
        build();
    }
}

void UpdatePage::build()
{
    lv_obj_clean(_column);
    round_ui::create_section(_column, "Firmware");
    round_ui::create_row(_column, nullptr, "Version", esp_app_get_description()->version, false);
    lv_label_set_text(round_ui::create_note(_column), "Updates come from your computer, by cable or Wi-Fi.");

    const std::vector<std::string> computers = host_link::computers();
    _shown = computers.size();
    round_ui::create_section(_column, "Allowed over Wi-Fi");
    for (const std::string &name : computers) {
        round_ui::create_row(_column, nullptr, name.c_str(), nullptr, false);
    }
    lv_label_set_text(round_ui::create_note(_column), "A new computer can ask while this page is open.");
    if (!computers.empty()) {
        round_ui::create_button(_column, LV_SYMBOL_TRASH, "Forget all", true, [](lv_event_t *e) {
            auto *page = static_cast<UpdatePage *>(lv_event_get_user_data(e));
            page->_dialog = round_ui::dialog_open("Forget all?", "Each computer has to be allowed again to use Wi-Fi.",
                                                  "Forget", true, [](lv_event_t *e) {
                auto *page = static_cast<UpdatePage *>(lv_event_get_user_data(e));
                if (round_ui::dialog_confirmed(e)) {
                    host_link::forget_computers();
                }
                round_ui::dialog_close(page->_dialog);
                page->_dialog = nullptr;
                page->refresh();
            }, page);
        }, this);
    }
}

} // namespace esp_brookesia::apps
