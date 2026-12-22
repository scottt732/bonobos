#include "UpdatePage.hpp"

#include <cstdio>

#include "esp_app_desc.h"
#include "host_link.hpp"
#include "releases.hpp"
#include "round_ui.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 1000;

const void *UpdatePage::icon() const
{
    return LV_SYMBOL_DOWNLOAD;
}

std::string UpdatePage::summary() const
{
    const std::string newer = releases::state().version;
    return newer.empty() ? std::string("Version ") + esp_app_get_description()->version : newer + " is available";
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
    if (!_dialog && (host_link::computers().size() != _shown || releases::revision() != _revision)) {
        build();
    }
}

void UpdatePage::build_firmware()
{
    _revision = releases::revision();
    const releases::State state = releases::state();
    const auto note = [this](const std::string &text) { lv_label_set_text(round_ui::create_note(_column), text.c_str()); };
    round_ui::create_section(_column, "Firmware");
    round_ui::create_row(_column, nullptr, "Version", esp_app_get_description()->version, false);
    if (!state.available) {
        note("Updates come from your computer, by cable or Wi-Fi.");
        return;
    }
    if (!state.version.empty()) {
        char size[24];
        snprintf(size, sizeof(size), "New, %.1f MB", state.size / 1e6);
        round_ui::create_row(_column, LV_SYMBOL_DOWNLOAD, state.version.c_str(), size, false);
        if (!state.notes.empty()) {
            note(state.notes);
        }
    }
    if (state.checking) {
        note("Checking...");
    } else if (!state.problem.empty()) {
        note(state.problem);
    } else if (state.version.empty()) {
        note(state.checked ? "This is the newest version." : "Looks for a new version once a day.");
    }
    if (!state.version.empty()) {
        round_ui::create_button(_column, nullptr, "Install", false, [](lv_event_t *) { releases::install(); }, nullptr);
    }
    lv_obj_t *check = round_ui::create_button(_column, LV_SYMBOL_REFRESH, "Check now", false, [](lv_event_t *) { releases::check(); }, nullptr);
    round_ui::set_enabled(check, !state.checking);
}

void UpdatePage::build()
{
    lv_obj_clean(_column);
    build_firmware();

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
