#include "Market.hpp"

#include <algorithm>
#include <utility>

#include "app_fonts.hpp"
#include "app_host.hpp"
#include "catalog.hpp"
#include "github.hpp"
#include "dial_service.h"
#include "round_ui.hpp"
#include "stores.hpp"

LV_IMG_DECLARE(img_app_market);

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 300;
static constexpr int QR_SIDE = 150;

static Market *self_of(lv_event_t *e)
{
    return static_cast<Market *>(lv_event_get_user_data(e));
}

static void note(lv_obj_t *column, const std::string &text, uint32_t color = round_ui::COLOR_HINT)
{
    lv_obj_t *label = round_ui::create_note(column);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
}

Market::Market(): App("Market", &img_app_market, true, true, false) {}

void Market::start()
{
    catalog::start();
}

void Market::remove(const std::string &id, std::function<void(const char *error)> done)
{
    catalog::remove(id, std::move(done));
}

bool Market::run()
{
    _screen = lv_screen_active();
    lv_obj_set_style_bg_color(_screen, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _root = _column = _dialog = nullptr;
    _scrolled = 0;
    catalog::check();
    open(View::Apps);
    _timer = lv_timer_create([](lv_timer_t *timer) {
        auto *market = static_cast<Market *>(lv_timer_get_user_data(timer));
        if (market->_shown != catalog::revision() && !market->_dialog) {
            market->build();
        }
    }, REFRESH_MS, this);
    dial_service_attach(dial_cb, this);
    return true;
}

bool Market::close()
{
    dial_service_detach(dial_cb, this);
    github::stop_sign_in();
    if (_timer) {
        lv_timer_delete(_timer);
        _timer = nullptr;
    }
    end_dialog();
    _screen = _root = _column = nullptr;        // Deleted by the system
    return true;
}

bool Market::pause()
{
    dial_service_detach(dial_cb, this);
    return true;
}

bool Market::resume()
{
    dial_service_attach(dial_cb, this);
    return true;
}

void Market::dial_cb(int steps, void *user)
{
    auto *market = static_cast<Market *>(user);
    if (market->_column && !market->_dialog) {
        round_ui::scroll_column(market->_column, steps);
    }
}

bool Market::back()
{
    go_back();
    return true;
}

void Market::go_back()
{
    if (_dialog) {
        end_dialog();
    } else if (_view == View::Apps) {
        notifyCoreClosed();
    } else if (_view == View::SignIn) {
        github::stop_sign_in();
        open(View::Store);
    } else {
        open(_view == View::Store ? View::Stores : View::Apps);
    }
}

void Market::open(View view)
{
    if (_view == View::Apps && _column) {
        _scrolled = lv_obj_get_scroll_y(_column);
    }
    _view = view;
    if (_root) {
        lv_obj_delete_async(_root);     // What was tapped may be in it
        _root = _column = nullptr;
    }
    build();
}

void Market::build()
{
    if (!_screen) {
        return;         // Closed since
    }
    int scrolled = _column ? lv_obj_get_scroll_y(_column) : _view == View::Apps ? _scrolled : 0;
    _shown = catalog::revision();
    if (_root) {
        lv_obj_delete_async(_root);
    }
    _root = round_ui::create_plain(_screen);
    lv_obj_set_size(_root, round_ui::SCREEN, round_ui::SCREEN);
    lv_obj_set_style_bg_color(_root, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_root, LV_OPA_COVER, LV_PART_MAIN);
    _column = round_ui::create_column(_root);
    const char *title = "Market";
    switch (_view) {
    case View::Apps:
        build_apps();
        break;
    case View::App:
        title = "Apps";
        build_app();
        break;
    case View::Stores:
        title = "Stores";
        build_stores();
        break;
    case View::Store:
        title = "Stores";
        build_store();
        break;
    case View::SignIn:
        title = "Sign in";
        build_sign_in();
        break;
    }
    round_ui::create_title(_root, title, [](lv_event_t *e) {
        lv_async_call([](void *user) {
            auto *market = static_cast<Market *>(user);
            if (market->_root) {
                market->go_back();
            }
        }, lv_event_get_user_data(e));
    }, this);
    lv_obj_update_layout(_column);
    lv_obj_scroll_to_y(_column, std::min<int>(scrolled, lv_obj_get_scroll_y(_column) + lv_obj_get_scroll_bottom(_column)), LV_ANIM_OFF);
}

// What a row opens, freed with the row
struct Target {
    Market *market;
    std::string id, store;
};

static void remember(lv_obj_t *row, Target target, lv_event_cb_t tapped)
{
    auto *kept = new Target(std::move(target));
    lv_obj_add_event_cb(row, tapped, LV_EVENT_CLICKED, kept);
    lv_obj_add_event_cb(row, [](lv_event_t *e) { delete static_cast<Target *>(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, kept);
}

void Market::build_apps()
{
    const catalog::State state = catalog::state();
    const auto row = [&](const catalog::Item &item) {
        std::string value = !item.problem.empty() ? "Can't be used"
                            : item.newer() ? "Update to " + item.version
                            : !item.installed.empty() && !item.other_store ? "Installed" : item.description;
        if (state.busy_with == item.id) {
            value = "Installing, " + std::to_string(state.percent) + "%";
        }
        remember(round_ui::create_row(_column, nullptr, item.name.c_str(), value.c_str(), true).obj,
                 {this, item.id, item.store}, [](lv_event_t *e) {
            const auto *target = static_cast<Target *>(lv_event_get_user_data(e));
            target->market->_id = target->id;
            target->market->_store = target->store;
            target->market->open(View::App);
        });
    };

    const int updates = std::count_if(state.items.begin(), state.items.end(), [](const auto &item) { return item.newer(); });
    if (updates > 0) {
        round_ui::create_section(_column, updates == 1 ? "1 update" : (std::to_string(updates) + " updates").c_str());
        for (const auto &item : state.items) {
            if (item.newer()) {
                row(item);
            }
        }
        lv_obj_t *button = round_ui::create_button(_column, LV_SYMBOL_DOWNLOAD, "Update all", false, [](lv_event_t *) {
            catalog::update_all();
        }, this);
        round_ui::set_enabled(button, state.busy_with.empty());
    }
    for (const catalog::Store &store : state.stores) {
        round_ui::create_section(_column, store.name.c_str());
        for (const auto &item : state.items) {
            if (item.store == store.key && !item.version.empty() && !item.newer()) {
                row(item);
            }
        }
        if (!store.problem.empty()) {
            note(_column, store.problem);
        }
    }
    bool first = true;
    for (const auto &item : state.items) {
        if (item.version.empty()) {
            if (std::exchange(first, false)) {
                round_ui::create_section(_column, "Also on this device");
            }
            row(item);
        }
    }

    round_ui::create_section(_column, "Options");
    const round_ui::Row automatic = round_ui::create_switch_row(_column, nullptr, "Update by itself", [](lv_event_t *e) {
        catalog::set_automatic(lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED));
    }, this);
    round_ui::set_switch(automatic.control, catalog::automatic());
    lv_obj_add_event_cb(round_ui::create_row(_column, nullptr, "Stores", std::to_string(state.stores.size()).c_str(), true).obj,
                        [](lv_event_t *e) { self_of(e)->open(View::Stores); }, LV_EVENT_CLICKED, this);
    lv_obj_t *button = round_ui::create_button(_column, LV_SYMBOL_REFRESH, state.checking ? "Checking" : "Check now", false,
                                               [](lv_event_t *) { catalog::check(); }, this);
    round_ui::set_enabled(button, !state.checking);
}

void Market::build_app()
{
    const catalog::State state = catalog::state();
    const catalog::Item *item = nullptr;
    for (const auto &found : state.items) {
        if (found.id == _id && (!item || found.store == _store)) {
            item = &found;
        }
    }
    if (!item) {
        note(_column, "It was removed.");
        return;
    }
    const bool here = (!item->installed.empty() || !item->problem.empty()) && !item->other_store, busy = state.busy_with == item->id;
    lv_obj_t *name = round_ui::create_label(_column, app_fonts::get(28), round_ui::COLOR_TEXT);
    lv_label_set_text(name, item->name.c_str());
    if (!item->description.empty()) {
        note(_column, item->description);
    }
    if (!item->version.empty() && (item->newer() || !here)) {
        lv_obj_t *button = round_ui::create_button(_column, LV_SYMBOL_DOWNLOAD, here ? "Update" : "Install", false, [](lv_event_t *e) {
            catalog::install(self_of(e)->_id, self_of(e)->_store);
        }, this);
        if (busy) {
            lv_label_set_text_fmt(lv_obj_get_child(button, -1), "%d%%", state.percent);
        }
        round_ui::set_enabled(button, state.busy_with.empty() && item->api <= app_host::api());
        if (item->api > app_host::api()) {
            note(_column, "It needs newer firmware.");
        }
    }
    if (state.failed == item->id) {
        note(_column, state.error, round_ui::COLOR_DANGER);
    }
    if (!item->problem.empty()) {
        note(_column, item->problem);
    }
    if (!item->installed.empty() && here) {
        round_ui::create_row(_column, nullptr, "Installed", item->installed.c_str(), false);
    }
    if (!item->version.empty()) {
        round_ui::create_row(_column, nullptr, "In the store", (item->version + ", " + std::to_string((item->size + 1023) / 1024) + " KB").c_str(), false);
    }
    std::string from = "Comes with BonobOS";
    if (item->store != stores::own_key()) {
        from = "Key " + stores::code(item->store);
        for (const auto &store : state.stores) {
            if (store.key == item->store) {
                from = store.name;
            }
        }
    }
    if (!item->store.empty()) {
        round_ui::create_row(_column, nullptr, "From", from.c_str(), false);
    }
    if (here) {
        lv_obj_t *button = round_ui::create_button(_column, LV_SYMBOL_TRASH, "Remove", true, [](lv_event_t *e) {
            self_of(e)->ask("Remove this app?", "Its settings are kept.", "Remove", [](lv_event_t *e) {
                if (round_ui::dialog_confirmed(e)) {
                    catalog::remove(self_of(e)->_id);
                }
                self_of(e)->end_dialog();
            });
        }, this);
        round_ui::set_enabled(button, state.busy_with.empty());
    }
}

void Market::build_stores()
{
    for (const catalog::Store &store : catalog::state().stores) {
        const char *value = store.sign_in ? "Sign in to see its apps" : store.official ? "Official" : store.repository.c_str();
        remember(round_ui::create_row(_column, nullptr, store.name.c_str(), value, true).obj, {this, "", store.key}, [](lv_event_t *e) {
            const auto *target = static_cast<Target *>(lv_event_get_user_data(e));
            target->market->_store = target->store;
            target->market->open(View::Store);
        });
    }
    note(_column, "Add one from a computer, with ./store add in its folder.");
}

void Market::build_store()
{
    const catalog::State state = catalog::state();
    const auto store = std::find_if(state.stores.begin(), state.stores.end(), [&](const auto &found) { return found.key == _store; });
    if (store == state.stores.end()) {
        note(_column, "It was removed.");
        return;
    }
    lv_obj_t *name = round_ui::create_label(_column, app_fonts::get(28), round_ui::COLOR_TEXT);
    lv_label_set_text(name, store->name.c_str());
    if (!store->repository.empty()) {
        note(_column, "github.com/" + store->repository);
    }
    note(_column, "Key " + stores::code(store->key));
    if (!store->problem.empty()) {
        note(_column, store->problem);
    }
    if (store->sign_in) {
        if (github::can_sign_in()) {
            round_ui::create_button(_column, nullptr, "Sign in", false, [](lv_event_t *e) {
                github::start_sign_in();
                self_of(e)->open(View::SignIn);
            }, this);
        } else {
            note(_column, "This version of BonobOS can't sign in yet. Install its apps from a computer.");
        }
    }
    if (!store->official) {
        round_ui::create_button(_column, LV_SYMBOL_TRASH, "Remove store", true, [](lv_event_t *e) {
            self_of(e)->ask("Remove this store?", "Its apps stop working until it is allowed again.", "Remove", [](lv_event_t *e) {
                Market *market = self_of(e);
                const bool yes = round_ui::dialog_confirmed(e);
                market->end_dialog();
                if (yes) {
                    catalog::forget_store(market->_store);
                    market->open(View::Stores);
                }
            });
        }, this);
    }
}

void Market::build_sign_in()
{
    const github::SignIn now = github::sign_in();
    if (now.step == github::SignIn::Step::Done) {
        note(_column, "Signed in. This device can read the stores you gave it, and nothing else.");
    } else if (now.step == github::SignIn::Step::Failed) {
        note(_column, now.error, round_ui::COLOR_DANGER);
        round_ui::create_button(_column, LV_SYMBOL_REFRESH, "Try again", false, [](lv_event_t *) { github::start_sign_in(); }, this);
    } else if (now.step == github::SignIn::Step::Waiting) {
        lv_obj_t *code = round_ui::create_label(_column, app_fonts::get(36), round_ui::COLOR_TEXT);
        lv_label_set_text(code, now.code.c_str());
        note(_column, "Type this code on your phone, at " + now.address);
        lv_obj_t *qr = lv_qrcode_create(_column);
        lv_qrcode_set_size(qr, QR_SIDE);
        lv_qrcode_set_dark_color(qr, lv_color_black());
        lv_qrcode_set_light_color(qr, lv_color_white());
        lv_qrcode_update(qr, now.address.data(), now.address.size());
        lv_obj_set_style_border_color(qr, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_border_width(qr, 10, LV_PART_MAIN);
    } else {
        note(_column, "Asking GitHub for a code");
    }
}

void Market::ask(const char *title, const char *text, const char *yes, lv_event_cb_t answered)
{
    end_dialog();
    _dialog = round_ui::dialog_open(title, text, yes, true, answered, this);
}

void Market::end_dialog()
{
    if (_dialog) {
        round_ui::dialog_close(_dialog);
        _dialog = nullptr;
    }
}

} // namespace esp_brookesia::apps
