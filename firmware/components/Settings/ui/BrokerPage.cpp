#include "BrokerPage.hpp"

#include <algorithm>
#include <iterator>

#include "esp_system.h"
#include "notice.hpp"
#include "os_config.hpp"
#include "round_ui.hpp"
#include "xlinx/link.hpp"
#include "xlinx_settings.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 500;
static constexpr uint32_t RESTART_MS = 500;         // For the notice to be drawn
static constexpr size_t MAX_LENGTH = 128;
static constexpr const char *KEYS[] = {"xlinx.uri", "xlinx.username", "xlinx.password"};
static constexpr const char *NAMES[] = {"Address", "User name", "Password"};

// A copy, as making one takes a while
static const xlinx::LinkState::View &link()
{
    static xlinx::LinkState::View s_view;
    if (xlinx::Link::version() != s_view.version) {
        s_view = xlinx::Link::view();
    }
    return s_view;
}

const void *BrokerPage::icon() const
{
    return LV_SYMBOL_SHUFFLE;
}

std::string BrokerPage::summary() const
{
    if (saved().values[ADDRESS].empty()) {
        return "Not set up";
    }
    return link().connected ? "Connected" : "Not connected";
}

BrokerPage::Login BrokerPage::saved()
{
    Login login;
    for (int i = 0; i < FIELDS; i++) {
        login.values[i] = os_config::get(KEYS[i]).value_or("");
    }
    return login;
}

void BrokerPage::open(lv_obj_t *root)
{
    _root = root;
    _saved = _typed = saved();
    std::fill(std::begin(_own), std::end(_own), false);
    _column = round_ui::create_column(root);
    _status = round_ui::create_note(_column);
    for (int i = 0; i < FIELDS; i++) {
        const round_ui::Row row = round_ui::create_row(_column, nullptr, NAMES[i], " ", true);
        lv_obj_set_user_data(row.obj, reinterpret_cast<void *>(static_cast<intptr_t>(i)));
        lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
            const auto field = static_cast<Field>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e))));
            static_cast<BrokerPage *>(lv_event_get_user_data(e))->type(field);
        }, LV_EVENT_CLICKED, this);
        _values[i] = row.value;
    }
    _error = round_ui::create_note(_column);
    lv_obj_set_style_text_color(_error, lv_color_hex(round_ui::COLOR_DANGER), LV_PART_MAIN);
    lv_obj_add_flag(_error, LV_OBJ_FLAG_HIDDEN);
    _use = round_ui::create_button(_column, nullptr, "Restart and use", false, [](lv_event_t *e) {
        auto *page = static_cast<BrokerPage *>(lv_event_get_user_data(e));
        if (page->_dialog || lv_obj_has_state(page->_use, LV_STATE_DISABLED)) {
            return;
        }
        page->_dialog = round_ui::dialog_open("Restart?", "The device restarts to use the new settings.", "Restart", false, [](lv_event_t *e) {
            auto *page = static_cast<BrokerPage *>(lv_event_get_user_data(e));
            const bool confirmed = round_ui::dialog_confirmed(e);
            page->pause();
            if (confirmed) {
                page->restart();
            }
        }, page);
    }, this);
    lv_label_set_text(round_ui::create_note(_column),
                      "xlinx lets this device control websites and apps. It needs the address of the same MQTT broker that xlinx uses, "
                      "such as 10.0.0.5 or broker.local:1883. Start it with mqtts:// for one on the internet.\n\n"
                      "With the cable, a computer can set this too: tools/bonobos.py xlinx");
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<BrokerPage *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
    show();
}

void BrokerPage::close()
{
    pause();
    closeTyping();          // Not from inside one of its own events here, so it can go at once
    lv_timer_delete(_timer);
    _timer = nullptr;
    _root = _column = _status = _error = _use = nullptr;
    for (lv_obj_t *&value : _values) {
        value = nullptr;
    }
    _saved = _typed = {};   // The password shouldn't stay around
}

void BrokerPage::pause()
{
    round_ui::dialog_close(_dialog);
    _dialog = nullptr;
}

bool BrokerPage::back()
{
    if (_dialog) {
        pause();
        return true;
    }
    if (_typing) {
        closeTyping();
        return true;
    }
    return false;
}

void BrokerPage::dial(int steps)
{
    if (_typing) {
        _typing->dial(steps);
    } else if (!_dialog) {
        round_ui::scroll_column(_column, steps);
    }
}

void BrokerPage::type(Field field)
{
    if (_typing || _dialog) {
        return;
    }
    static constexpr const char *HEADINGS[] = {"Address of", "User name for", "Password for"};
    _field = field;
    _typing = new TypingView(_root, {
        .heading = HEADINGS[field],
        .name = "the MQTT broker",
        .done = "Done",
        // A password is typed anew, as nobody should be able to read the one that is there
        .text = field == ADDRESS ? xlinx_link::address_of(_typed.values[ADDRESS]) : field == NAME ? _typed.values[NAME] : "",
        .max_length = MAX_LENGTH,
        .set = field == ADDRESS ? TypingView::DIGITS : TypingView::SMALL,
    }, [](void *ctx, const char *text) {
        auto *page = static_cast<BrokerPage *>(ctx);
        if (text) {
            page->typed(text);
        }
        // This runs in an event of the view
        lv_async_call([](void *ctx) { static_cast<BrokerPage *>(ctx)->closeTyping(); }, page);
    }, this);
}

void BrokerPage::typed(const std::string &text)
{
    fail(nullptr);
    if (_field != ADDRESS || text.empty()) {
        _typed.values[_field] = text;
    } else if (text != xlinx_link::address_of(_typed.values[ADDRESS])) {
        if (const auto uri = xlinx_link::uri_from(text)) {
            _typed.values[ADDRESS] = *uri;
        } else {
            fail("That can't be an address. Type it like 10.0.0.5 or broker.local:1883.");
        }
    }
    _own[_field] = true;
    const bool same = xlinx_link::same_broker(_saved.values[ADDRESS], _typed.values[ADDRESS]);
    for (const Field field : {NAME, PASSWORD}) {
        if (!_own[field]) {
            _typed.values[field] = same ? _saved.values[field] : "";
        }
    }
    show();
}

void BrokerPage::closeTyping()
{
    delete _typing;
    _typing = nullptr;
}

static void set_text(lv_obj_t *label, const std::string &text)
{
    if (text != lv_label_get_text(label)) {
        lv_label_set_text(label, text.c_str());
    }
}

void BrokerPage::show()
{
    const std::string address = xlinx_link::address_of(_typed.values[ADDRESS]);
    const std::string texts[] = {address, _typed.values[NAME], _typed.values[PASSWORD].empty() ? "" : "Set"};
    for (int i = 0; i < FIELDS; i++) {
        set_text(_values[i], texts[i].empty() ? "Not set" : texts[i]);
        lv_obj_remove_flag(_values[i], LV_OBJ_FLAG_HIDDEN);
    }
    round_ui::set_enabled(_use, _typed != _saved);
    refresh();
}

void BrokerPage::refresh()
{
    const xlinx::LinkState::View &now = link();
    std::string text;
    if (_typed != _saved) {
        text = "Changed, but not in use yet.";
        if (!_saved.values[PASSWORD].empty() && _typed.values[PASSWORD].empty() && !_own[PASSWORD]) {
            text += "\nThis is another broker, so type its user name and password.";
        }
    } else if (_saved.values[ADDRESS].empty()) {
        text = "Not set up.";
    } else if (now.trouble) {
        text = std::string(now.trouble->title) + "\n" + now.trouble->help;
    } else {
        text = now.connected ? "Connected." : "Connecting...";
    }
    set_text(_status, text);
}

void BrokerPage::fail(const char *why)
{
    set_text(_error, why ? why : "");
    lv_obj_set_flag(_error, LV_OBJ_FLAG_HIDDEN, !why);
}

void BrokerPage::restart()
{
    if (const char *why = _busy ? _busy() : nullptr) {
        fail(why);
        return;
    }
    for (const Field i : {PASSWORD, NAME, ADDRESS}) {        // The address last: if one fails, no old login goes to a new broker
        if (_typed.values[i] != _saved.values[i] && !os_config::set(KEYS[i], _typed.values[i])) {
            fail("This can't be saved.");
            return;
        }
    }
    host_link::notice::show({.kind = host_link::notice::Kind::Working, .title = "Restarting", .text = "Back in a few seconds."});
    lv_timer_create([](lv_timer_t *) { esp_restart(); }, RESTART_MS, nullptr);
}

} // namespace esp_brookesia::apps
