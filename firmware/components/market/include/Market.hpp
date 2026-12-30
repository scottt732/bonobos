#pragma once

#include <functional>
#include <string>

#include "lvgl.h"
#include "systems/phone/esp_brookesia_phone_app.hpp"

namespace esp_brookesia::apps {

/** Finds, installs, updates and removes apps of the stores allowed on this device. See docs/apps.md. */
class Market: public systems::phone::App {
public:
    Market();

    /** Looks for updates once a day */
    static void start();

    /** Removes an app but not its settings. `done` gets why not, or null, on another task. */
    static void remove(const std::string &id, std::function<void(const char *error)> done);

protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;

private:
    enum class View { Apps, App, Stores, Store, SignIn };

    View _view = View::Apps;
    std::string _id, _store;            // Of the open app or store
    int _shown = -1;                    // Revision
    int _scrolled = 0;                  // In the list of apps
    lv_obj_t *_screen = nullptr;        // While it is open. Another app or the home screen may be in front.
    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_dialog = nullptr;
    lv_timer_t *_timer = nullptr;

    void open(View view);
    void build();
    void build_apps();
    void build_app();
    void build_stores();
    void build_store();
    void build_sign_in();
    void ask(const char *title, const char *text, const char *yes, lv_event_cb_t answered);
    void end_dialog();
    void go_back();
    static void dial_cb(int steps, void *user);
};

} // namespace esp_brookesia::apps
