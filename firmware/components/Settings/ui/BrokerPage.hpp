#pragma once

#include <cstdint>

#include "SettingsPage.hpp"
#include "TypingView.hpp"

namespace esp_brookesia::apps {

/**
 * @brief How the device reaches xlinx: the address of the broker, a name and a password
 *
 * What is typed here is kept until the page closes, and saved together with a restart. The saved login is only for the
 * broker it was saved for: otherwise whoever holds the device could send it to one of their own, and read it there.
 */
class BrokerPage: public SettingsPage {
public:
    /** busy says why an app can't be cut off now, or null */
    explicit BrokerPage(const char *(*busy)()): _busy(busy) {}
    const char *title() const override
    {
        return "xlinx";
    }
    const void *icon() const override;
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;
    void pause() override;

private:
    enum Field { ADDRESS, NAME, PASSWORD, FIELDS };
    struct Login {
        std::string values[FIELDS];     // The address as in the settings, with mqtt://
        bool operator==(const Login &) const = default;
    };

    const char *(*_busy)();
    Login _saved, _typed;
    Field _field = ADDRESS;             // The one that is being typed
    bool _own[FIELDS] = {};             // Typed since the page was opened
    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_status = nullptr;
    lv_obj_t *_error = nullptr;
    lv_obj_t *_values[FIELDS] = {};
    lv_obj_t *_use = nullptr;
    lv_obj_t *_dialog = nullptr;
    lv_timer_t *_timer = nullptr;
    TypingView *_typing = nullptr;

    static Login saved();
    void type(Field field);
    void typed(const std::string &text);
    void closeTyping();
    void show();
    void refresh();
    void fail(const char *why);
    void restart();
};

} // namespace esp_brookesia::apps
