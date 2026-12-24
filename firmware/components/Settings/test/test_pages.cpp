// Opens the pages on a pretend screen and taps through them. With a folder, it also saves what they look like.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "AdvancedPage.hpp"
#include "HomeAssistantPage.hpp"
#include "StoragePage.hpp"
#include "SystemPage.hpp"
#include "UpdatePage.hpp"
#include "VoicePage.hpp"
#include "app_fonts.hpp"
#include "esp_system.h"
#include "ha_link.hpp"
#include "notice.hpp"
#include "os_config.hpp"
#include "releases.hpp"
#include "round_ui.hpp"
#include "sim.hpp"
#include "wifi_service.h"
#include "xlinx/link.hpp"

static int s_failed;
#define CHECK(what) do { if (!(what)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #what); s_failed++; } } while (0)

// What the pages use, pretended

static std::map<std::string, std::string> s_config;
static bool s_saves = true, s_enabled = true, s_wifi = true, s_connected, s_answered;
static std::optional<bool> s_answers;
static const char *s_busy;
static int s_restarts, s_asked;
static std::string s_newer;
static xlinx::LinkState::View s_link;

namespace os_config {
std::optional<std::string> get(const char *key)
{
    const auto it = s_config.find(key);
    return it == s_config.end() ? std::nullopt : std::optional(it->second);
}
bool set(const char *key, const std::string &value)
{
    if (s_saves) {
        s_config[key] = value;
    }
    return s_saves;
}
} // namespace os_config

namespace ha_link {
void enable(bool on)
{
    s_enabled = on;
    s_connected = s_connected && on;
}
bool is_enabled() { return s_enabled; }
std::string name() { return "bonobos-12ab34"; }
Snapshot get(size_t) { return {.connected = s_connected, .state = {}}; }
bool actions_answered() { return s_answered; }
} // namespace ha_link

namespace voice {
std::optional<bool> home_answers() { return s_answers; }
void assistant_opened() { s_asked++; }
AssistantView assistant()
{
    AssistantView view;
    view.answers = s_answers;
    return view;
}
} // namespace voice

namespace releases {
State state()
{
    State state;
    state.version = s_newer;
    return state;
}
} // namespace releases

namespace app_fonts {
const lv_font_t *get(int size)
{
    switch (size) {
    case 16: return &lv_font_montserrat_16;
    case 18: return &lv_font_montserrat_18;
    case 22: return &lv_font_montserrat_22;
    case 24: return &lv_font_montserrat_24;
    case 26: return &lv_font_montserrat_26;
    case 40: return &lv_font_montserrat_40;
    default: return &lv_font_montserrat_20;
    }
}
const lv_font_t *text() { return &lv_font_montserrat_20; }
} // namespace app_fonts

namespace host_link::notice {
void show(const View &) {}
} // namespace host_link::notice

extern "C" void esp_restart(void) { s_restarts++; }
extern "C" void wifi_service_get_info(wifi_service_info_t *info)
{
    *info = {};
    info->state = s_wifi ? WIFI_SERVICE_CONNECTED : WIFI_SERVICE_IDLE;
    strcpy(info->ip, s_wifi ? "192.168.20.31" : "");
}

xlinx::LinkState::View xlinx::Link::view() { return s_link; }
uint32_t xlinx::Link::version() { return s_link.version; }

// Pages that have nothing to do with it
namespace esp_brookesia::apps {
static int s_open;
#define PRETEND(Page, symbol, text)                             \
    const void *Page::icon() const { return symbol; }           \
    std::string Page::summary() const { return text; }          \
    void Page::open(lv_obj_t *) { s_open++; }                   \
    void Page::close() { s_open--; }                            \
    bool Page::back() { return false; }                         \
    void Page::dial(int) {}
PRETEND(VoicePage, LV_SYMBOL_AUDIO, s_enabled ? "Preferred" : "Off")
PRETEND(StoragePage, LV_SYMBOL_SD_CARD, "14.2 of 29.7 GB free")
PRETEND(UpdatePage, LV_SYMBOL_DOWNLOAD, s_newer.empty() ? "Version 0.2.0" : s_newer + " is available")
void StoragePage::pause() {}
void UpdatePage::pause() {}
} // namespace esp_brookesia::apps

using namespace esp_brookesia::apps;

static const char *s_pictures;

static void picture(const char *name)
{
    if (s_pictures) {
        sim::save(std::string(s_pictures) + "/" + name + ".ppm", {0, 0, sim::width - 1, sim::height - 1}, true, false);
    }
}

static bool visible(lv_obj_t *obj)
{
    for (; obj; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) {
            return false;
        }
    }
    return true;
}

// "=" before it asks for the whole text
static bool says(const char *label, const char *text)
{
    return *text == '=' ? !strcmp(label, text + 1) : strstr(label, text) != nullptr;
}

static lv_obj_t *find(lv_obj_t *from, const char *text)
{
    if (lv_obj_check_type(from, &lv_label_class) && says(lv_label_get_text(from), text) && visible(from)) {
        return from;
    }
    for (int i = static_cast<int>(lv_obj_get_child_count(from)) - 1; i >= 0; i--) {     // The one on top first
        if (lv_obj_t *found = find(lv_obj_get_child(from, i), text)) {
            return found;
        }
    }
    return nullptr;
}

static lv_obj_t *shown(const char *text)
{
    lv_obj_t *found = find(lv_layer_top(), text);
    return found ? found : find(lv_screen_active(), text);
}

static void tap(const char *text)
{
    lv_obj_t *obj = shown(text);
    if (!obj) {
        printf("Nothing says \"%s\"\n", text);
        s_failed++;
        return;
    }
    lv_obj_scroll_to_view_recursive(obj, LV_ANIM_OFF);
    sim::run(50);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    sim::tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
    sim::run(100);
}

// As Settings does it
struct Opened {
    SettingsPage &page;
    lv_obj_t *root;
    int left = 0;

    explicit Opened(SettingsPage &page): page(page), root(round_ui::create_plain(lv_screen_active()))
    {
        lv_obj_set_size(root, round_ui::SCREEN, round_ui::SCREEN);
        lv_obj_set_style_bg_color(root, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(root, LV_OPA_COVER, LV_PART_MAIN);
        page.open(root);
        round_ui::create_title(root, page.title(), [](lv_event_t *e) {
            static_cast<Opened *>(lv_event_get_user_data(e))->left++;
        }, this);
        sim::run(100);
    }
    ~Opened()
    {
        page.close();
        lv_obj_delete(root);
        sim::run(1000);
    }
};

static void test_home_assistant()
{
    HomeAssistantPage page([] { return s_busy; });
    {
        Opened opened(page);
        CHECK(s_asked == 1);
        CHECK(shown("Waiting for Home Assistant") && shown("bonobos-12ab34"));
        picture("ha-waiting");
        page.dial(4);
        sim::run(600);
        CHECK(shown("192.168.20.31\n6053"));
        picture("ha-waiting-2");
        s_connected = true;
        s_answers = false;
        sim::run(600);
        CHECK(shown("may not do things there yet") && !shown("192.168.20.31"));
        page.dial(-10);
        sim::run(600);
        picture("ha-not-allowed");
        s_answers = true;
        s_answered = true;
        sim::run(600);
        CHECK(shown("may do things there."));
        picture("ha-connected");

        // An app such as the faucet needs it to stop the water
        s_busy = "The water is running.";
        tap("=Connect");
        CHECK(s_enabled && !s_config.count(HomeAssistantPage::KEY) && shown("The water is running."));
        CHECK(!shown("can't find or use"));
        s_busy = nullptr;
        s_saves = false;
        tap("=Connect");
        CHECK(s_enabled && shown("can't be saved"));
        s_saves = true;
        tap("=Connect");
        CHECK(shown("=Off"));
        CHECK(!s_enabled && s_config[HomeAssistantPage::KEY] == "off" && shown("can't find or use") && !shown("can't be saved"));
        picture("ha-off");
        tap("Voice");                   // Nothing to set there without it
        CHECK(s_open == 0);
        s_busy = "The water is running.";       // Turning it on harms nothing
        tap("=Connect");
        s_busy = nullptr;
        CHECK(s_enabled && s_config[HomeAssistantPage::KEY] == "on" && shown("Waiting for Home Assistant"));

        tap("Voice");
        CHECK(s_open == 1 && !shown("=Connect"));
        tap(LV_SYMBOL_LEFT "  Voice");
        CHECK(s_open == 0 && shown("=Connect") && opened.left == 0);
        tap(LV_SYMBOL_LEFT "  Home Assistant");
        CHECK(opened.left == 1);
        tap("Voice");
        CHECK(page.back() && s_open == 0 && !page.back());
        tap("Voice");                   // And leaving with it open
    }
    CHECK(s_open == 0);
    CHECK(page.summary() == "Not connected");
}

static void test_system()
{
    SystemPage page;
    CHECK(page.summary() == "Storage, update");
    Opened opened(page);
    picture("system");
    s_newer = "0.3.0";
    sim::run(600);
    CHECK(page.summary() == "0.3.0 is available" && shown("0.3.0 is available"));
    tap("Storage");
    CHECK(s_open == 1);
    page.dial(1);
    page.pause();
    CHECK(page.back() && s_open == 0);
}

static void type(const char *text)
{
    // The big character is the only one in its size, so each one is dialled to and tapped
    static const char *const SETS[] = {"abcdefghijklmnopqrstuvwxyz", "", "0123456789.:"};
    static const char *const NAMES[] = {"abc", "", "123"};
    static int s_at[3];
    static const void *s_for;
    if (s_for != shown("the MQTT broker")) {
        s_for = shown("the MQTT broker");
        s_at[0] = s_at[1] = s_at[2] = 0;
    }
    for (; *text; text++) {
        const int set = strchr(SETS[0], *text) ? 0 : 2;
        const int to = static_cast<int>(strchr(SETS[set], *text) - SETS[set]);
        tap(NAMES[set]);
        while (s_at[set] < to) {
            sim::tap(466 / 2 + 64, 248);
            s_at[set]++;
        }
        while (s_at[set] > to) {
            sim::tap(466 / 2 - 64, 248);
            s_at[set]--;
        }
        sim::tap(466 / 2, 248);
    }
}

static void test_broker()
{
    const auto version = [] { s_link.version++; };
    s_config["xlinx.uri"] = "mqtt://someone:secret@10.1.1.5:1883";
    s_config["xlinx.username"] = "knob";
    s_config["xlinx.password"] = "hunter2";
    s_link.connected = true;
    version();
    AdvancedPage page([] { return s_busy; });
    Opened opened(page);
    CHECK(shown("Connected"));
    picture("advanced");
    tap("xlinx");
    CHECK(shown("10.1.1.5:1883") && shown("knob") && !shown("secret") && !shown("hunter2"));
    picture("broker");
    static const xlinx::Trouble REFUSED = {"login.refused", "The broker didn't accept the sign-in", "Check the user name and password."};
    s_link.connected = false;
    s_link.trouble = &REFUSED;
    version();
    sim::run(600);
    CHECK(shown("didn't accept the sign-in"));
    picture("broker-refused");
    tap("Restart and use");             // Nothing has changed
    CHECK(!shown("Restart?"));

    tap("Address");
    CHECK(shown("Address of"));
    picture("typing");
    // The password isn't shown to who picks up the device. Cancel changes nothing.
    tap(LV_SYMBOL_CLOSE);
    CHECK(!shown("Address of") && !shown("not in use yet"));
    tap("Password");
    CHECK(!shown("hunter2") && shown("Turn the dial"));
    CHECK(page.back() && !shown("Turn the dial") && shown("10.1.1.5:1883"));

    tap("Address");
    lv_obj_t *erase = shown(LV_SYMBOL_BACKSPACE);
    lv_area_t area;
    lv_obj_get_coords(erase, &area);
    sim::press((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);       // Held until nothing is left
    sim::run(3000);
    sim::release();
    CHECK(shown("Turn the dial"));
    type("a:b");
    CHECK(shown("a:b|"));
    tap("Done");
    CHECK(shown("can't be an address") && shown("10.1.1.5:1883") && !shown("not in use yet"));
    tap("Address");
    tap(LV_SYMBOL_BACKSPACE);
    CHECK(shown("10.1.1.5:188|"));
    type("4");
    tap("Done");
    CHECK(shown("10.1.1.5:1884") && shown("not in use yet") && !shown("can't be an address"));
    CHECK(s_config["xlinx.uri"] == "mqtt://someone:secret@10.1.1.5:1883");
    picture("broker-changed");

    tap("Restart and use");
    CHECK(shown("Restart?"));
    picture("broker-restart");
    tap("Cancel");
    CHECK(!shown("Restart?") && s_restarts == 0);
    s_busy = "The water is running.";
    tap("Restart and use");
    tap("Restart");
    sim::run(1000);
    CHECK(s_restarts == 0 && shown("The water is running.") && s_config["xlinx.uri"] == "mqtt://someone:secret@10.1.1.5:1883");
    s_busy = nullptr;
    tap("Restart and use");
    tap("Restart");
    sim::run(700);
    CHECK(s_restarts == 1 && s_config["xlinx.uri"] == "mqtt://10.1.1.5:1884" && s_config["xlinx.password"] == "hunter2");

    // To another broker the saved login doesn't go, and back at the old address it is there again
    tap("Address");
    tap(LV_SYMBOL_BACKSPACE);
    tap(LV_SYMBOL_BACKSPACE);
    tap(LV_SYMBOL_BACKSPACE);
    tap(LV_SYMBOL_BACKSPACE);
    tap(LV_SYMBOL_BACKSPACE);
    type("6");
    tap("Done");
    CHECK(shown("10.1.1.56") && !shown("knob") && !shown("Set") && shown("type its user name and password"));
    picture("broker-other");
    tap("Address");
    tap(LV_SYMBOL_BACKSPACE);
    tap("Done");
    CHECK(shown("knob") && shown("Set") && !shown("type its user name and password"));
    tap("Address");
    type("6");
    tap("Done");
    tap("Password");
    type("b");
    tap("Done");
    CHECK(shown("Set") && !shown("type its user name and password"));
    tap("Restart and use");
    tap("Restart");
    sim::run(700);
    // The restart of this test returns, so its timer goes on counting
    CHECK(s_restarts > 1 && s_config["xlinx.uri"] == "mqtt://10.1.1.56" && s_config["xlinx.username"].empty() && s_config["xlinx.password"] == "b");
}

int main(int argc, char **argv)
{
    s_pictures = argc > 1 ? argv[1] : nullptr;
    sim::start(466, 466, "");
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), LV_PART_MAIN);
    test_home_assistant();
    test_system();
    test_broker();
    printf(s_failed ? "%d checks failed\n" : "all passed\n", s_failed);
    return s_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
