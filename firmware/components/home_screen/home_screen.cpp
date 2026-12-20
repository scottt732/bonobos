#include "home_screen.hpp"

#include <string>
#include <vector>

#include "Market.hpp"
#include "app_host.hpp"
#include "board_app.h"
#include "os_config.hpp"
#include "round_ui.hpp"

using esp_brookesia::apps::Market;
namespace round_ui = esp_brookesia::apps::round_ui;

namespace home_screen {

static constexpr const char *ORDER = "home";       // Names, with commas between them

static esp_brookesia::systems::phone::Phone *s_phone;
static lv_obj_t *s_dialog;
static std::string s_removing;

static std::string name_of(int id)
{
    const std::string app = app_host::id_of(id);
    if (!app.empty()) {
        return app;
    }
    return s_phone->getDisplay().getAppLauncher()->getName(id);
}

static void save()
{
    std::string order;
    for (const int id : s_phone->getDisplay().getAppLauncher()->getOrder()) {
        const std::string name = name_of(id);
        if (!name.empty()) {
            order += (order.empty() ? "" : ",") + name;
        }
    }
    if (os_config::get(ORDER) != order) {
        os_config::set(ORDER, order);
    }
}

static void close_dialog()
{
    round_ui::dialog_close(s_dialog);
    s_dialog = nullptr;
}

static void removed(const char *error)
{
    if (!error) {
        return;
    }
    board_display_lock(-1);
    if (!s_dialog) {
        s_dialog = round_ui::dialog_open("Not removed", error, "OK", false, [](lv_event_t *) { close_dialog(); }, nullptr);
    }
    board_display_unlock();
}

static void ask(int id)
{
    s_removing = app_host::id_of(id);
    if (s_dialog || s_removing.empty()) {
        return;
    }
    const std::string title = "Remove " + s_phone->getDisplay().getAppLauncher()->getName(id) + "?";
    s_dialog = round_ui::dialog_open(title.c_str(), "Its settings are kept.", "Remove", true, [](lv_event_t *e) {
        if (round_ui::dialog_confirmed(e)) {
            Market::remove(s_removing, removed);
        }
        close_dialog();
    }, nullptr);
}

void start(esp_brookesia::systems::phone::Phone &phone)
{
    s_phone = &phone;
    auto *launcher = phone.getDisplay().getAppLauncher();
    const std::string saved = os_config::get(ORDER).value_or("");
    std::vector<int> order;
    for (size_t at = 0; at < saved.size();) {
        const size_t end = std::min(saved.find(',', at), saved.size());
        const std::string name = saved.substr(at, end - at);
        for (const int id : launcher->getOrder()) {
            if (name_of(id) == name) {
                order.push_back(id);
            }
        }
        at = end + 1;
    }
    launcher->setOrder(order);
    launcher->setHooks({
        .removable = [](int id) { return !app_host::id_of(id).empty(); },
        .remove = ask,
        .changed = save,
    });
}

} // namespace home_screen
