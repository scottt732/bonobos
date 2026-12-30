#include "app_host.hpp"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <mutex>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "app_fonts.hpp"
#include "board_app.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "flash_files.hpp"
#include "dial_service.h"
#include "two_fingers_service.hpp"
#include "package.hpp"
#include "png.h"
#include "program.hpp"
#include "round_ui.hpp"
#include "settings.hpp"
#include "stores.hpp"
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "control_panel.hpp"
#include "voice.hpp"

namespace app_host {

namespace round_ui = esp_brookesia::apps::round_ui;
using esp_brookesia::systems::phone::App;
using esp_brookesia::systems::phone::Phone;

static const char *TAG = "app_host";
static constexpr const char *INCOMING = ".new-";
static constexpr int ICON = 112;
static constexpr uint32_t DEFAULT_TICK_MS = 250;
// In the data folder of an app that stays. Renamed while it is started after a restart, and back when
// that went well, so that an app that crashes the device isn't started again and again.
static constexpr const char *STAYS = "/stays";
static constexpr const char *STARTING = "/starting";
static constexpr uint32_t WENT_WELL_MS = 20000;

static std::string apps_folder()
{
    return std::string(flash_files::ROOT) + "/apps";
}

namespace {

// What the home screen shows. It keeps pointers to these, so they stay where they are.
struct Face {
    std::string id, name;
    lv_image_dsc_t icon = {};
    std::unique_ptr<uint8_t, decltype(&heap_caps_free)> pixels{nullptr, heap_caps_free};

    explicit Face(const Package &package): id(package.id), name(package.name)
    {
        const auto file = package.read("icon.png");
        png_image png = {};
        png.version = PNG_IMAGE_VERSION;
        if (!file || !png_image_begin_read_from_memory(&png, file->data(), file->size())) {
            return;
        }
        png.format = PNG_FORMAT_BGRA;
        if (png.width == ICON && png.height == ICON) {
            pixels.reset(static_cast<uint8_t *>(heap_caps_aligned_alloc(64, PNG_IMAGE_SIZE(png), MALLOC_CAP_SPIRAM)));
        }
        if (!pixels || !png_image_finish_read(&png, nullptr, pixels.get(), 0, nullptr)) {
            ESP_LOGW(TAG, "%s: the icon can't be used", id.c_str());
            png_image_free(&png);
            pixels.reset();
            return;
        }
        icon.header.magic = LV_IMAGE_HEADER_MAGIC;
        icon.header.cf = LV_COLOR_FORMAT_ARGB8888;
        icon.header.w = icon.header.h = ICON;
        icon.header.stride = ICON * 4;
        icon.data_size = ICON * ICON * 4;
        icon.data = pixels.get();
    }

    // An update's icon goes where the old one is, because the home screen draws from there. With the LVGL lock
    void draw_as(const Face &newer)
    {
        if (pixels && newer.pixels) {
            memcpy(pixels.get(), newer.pixels.get(), icon.data_size);
            lv_image_cache_drop(&icon);
            lv_obj_invalidate(lv_screen_active());
        }
    }
};

esp_brookesia::systems::base::App::Config base_config(const Face &face)
{
    auto config = esp_brookesia::systems::base::App::Config::SIMPLE_CONSTRUCTOR(
                      face.name.c_str(), face.pixels ? &face.icon : nullptr, true);
    // It would delete the timer that keeps an app going after its screen is closed
    config.flags.enable_recycle_resource = 0;
    return config;
}

class HostedApp;

// With the LVGL lock
Phone *s_phone;
std::mutex s_changing;                  // One app is installed or removed at a time
std::vector<HostedApp *> s_apps;        // Stay until the device restarts

// One installed app on the home screen. Its code is in memory only while it is used.
class HostedApp: public App {
public:
    explicit HostedApp(std::unique_ptr<Face> face):
        App(base_config(*face), App::Config::SIMPLE_CONSTRUCTOR(nullptr, false, false)), _face(std::move(face)) {}

    const std::string &id() const { return _face->id; }
    const char *busy() const { return _program && app().busy ? app().busy() : nullptr; }
    const bos_self_t *self() const { return _self.get(); }
    void stay(bool stay);
    bool show();
    void leave();
    void updated(const Face &newer)
    {
        _updated = _program != nullptr;
        _face->draw_as(newer);
    }
    void start_again();                         // After a restart, if it stayed
    bool end();                                 // Closes it if it was only left. True once it can be removed.
    bool unload();                              // False while it is open

protected:
    bool run() override;
    bool back() override;
    bool close() override;
    bool pause() override;
    bool resume() override;

private:
    const bos_app_t &app() const { return _program->app(); }
    const char *load();
    void tick();
    void in_front(bool front);
    static void turn_cb(int steps, void *user);
    static void two_fingers_cb(TwoFingers::What what, void *user);

    std::unique_ptr<Face> _face;
    std::unique_ptr<bos_self_t> _self;           // Outlives the program, which uses it until the end
    std::unique_ptr<Program> _program;
    lv_timer_t *_timer = nullptr;
    int _screens = 0;                           // Not yet deleted; they draw with the app's code
    bool _open = false;
    bool _front = false;
    bool _updated = false;                      // A newer version is installed than is in memory
    uint32_t _started_again = 0;                // When, or 0
};

const char *HostedApp::load()
{
    const int64_t started = esp_timer_get_time();
    const char *error;
    const auto package = Package::open(apps_folder() + "/" + id(), id(), error);
    if (!package) {
        return error;
    }
    if (package->api > BOS_API) {
        return "This app needs newer firmware.";
    }
    const auto code = package->read("app.so");
    if (!code) {
        return "This app is damaged. Install it again.";
    }
    _self = std::make_unique<bos_self_t>(id());
    _self->stay = _started_again != 0;
    _program = Program::load(*code, _self.get(), error);
    if (!_program) {
        _self.reset();
        return error;
    }
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<HostedApp *>(lv_timer_get_user_data(timer))->tick();
    }, app().tick_ms ? app().tick_ms : DEFAULT_TICK_MS, this);
    if (app().start) {
        app().start();
    }
    ESP_LOGI(TAG, "%s %s started in %d ms", id().c_str(), package->version.c_str(),
             static_cast<int>((esp_timer_get_time() - started) / 1000));
    return nullptr;
}

void HostedApp::tick()
{
    if (app().tick) {
        app().tick();
    }
    _self->save();
    if (_started_again && lv_tick_elaps(_started_again) > WENT_WELL_MS) {
        _started_again = 0;
        const std::string folder = _self->folder();
        _self->stay ? rename((folder + STARTING).c_str(), (folder + STAYS).c_str())
                    : unlink((folder + STARTING).c_str());
    }
    const bool replace = _updated && !_started_again;       // Its files are only in place after that
    if (replace && _open && !_front && !busy()) {
        notifyCoreClosed();         // It was only left, not closed. The new version takes over below.
        return;
    }
    if (!_open && _screens == 0 && !busy() && (!_self->stay || replace)) {
        const bool stay = _self->stay;
        _updated = false;
        _started_again = 0;
        lv_timer_delete(_timer);
        _timer = nullptr;
        _program.reset();
        _self.reset();
        ESP_LOGI(TAG, "%s ended", id().c_str());
        if (stay) {
            start_again();
        }
    }
}

void HostedApp::in_front(bool front)
{
    if (front == _front) {
        return;
    }
    _front = front;
    _self->in_front = front;
    control_panel::set_menu(front ? _self->menu : control_panel::Menu());
    if (front) {
        dial_service_attach(turn_cb, this);
        two_fingers::listen(two_fingers_cb, this);
    } else {
        two_fingers::stop_listening(this);
        dial_service_detach(turn_cb, this);
        control_panel::set_hidden(false);
    }
}

void HostedApp::turn_cb(int steps, void *user)
{
    const HostedApp *hosted = static_cast<HostedApp *>(user);
    if (hosted->app().turn) {
        hosted->app().turn(steps);
    }
}

void HostedApp::two_fingers_cb(TwoFingers::What what, void *user)
{
    const HostedApp *hosted = static_cast<HostedApp *>(user);
    // The panel, or the app's own menu, lies over it
    if (hosted->_self->two_fingers && !control_panel::is_shown()) {
        hosted->_self->two_fingers(what == TwoFingers::What::Tap ? BOS_TWO_FINGERS_TAP :
                                   what == TwoFingers::What::Left ? BOS_TWO_FINGERS_LEFT : BOS_TWO_FINGERS_RIGHT);
    }
}

bool HostedApp::run()
{
    lv_obj_t *screen = lv_screen_active();
    if (const char *error = _program ? nullptr : load()) {
        ESP_LOGW(TAG, "%s: %s", id().c_str(), error);
        lv_obj_set_style_bg_color(screen, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_t *label = round_ui::create_label(screen, app_fonts::text(), round_ui::COLOR_TEXT);
        lv_obj_set_width(label, round_ui::CARD_WIDTH);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_label_set_text(label, error);
        lv_obj_center(label);
        return true;
    }
    _screens++;
    lv_obj_add_event_cb(screen, [](lv_event_t *e) {
        static_cast<HostedApp *>(lv_event_get_user_data(e))->_screens--;
    }, LV_EVENT_DELETE, this);
    _open = true;
    if (app().open) {
        app().open(screen);
    }
    in_front(true);
    return true;
}

bool HostedApp::back()
{
    return (_open && app().back && app().back()) || notifyCoreClosed();
}

bool HostedApp::close()
{
    if (_open) {
        in_front(false);
        if (app().close) {
            app().close();
        }
        _self->save();
        _open = false;
    }
    return true;
}

bool HostedApp::pause()
{
    in_front(false);
    if (_open && app().pause) {
        app().pause();
    }
    return true;
}

bool HostedApp::resume()
{
    if (_open) {
        if (app().resume) {
            app().resume();
        }
        in_front(true);
    }
    return true;
}

void HostedApp::stay(bool stay)
{
    if (stay == _self->stay) {
        return;
    }
    _self->stay = stay;
    if (_started_again) {
        return;         // tick() takes care of the files when that went well
    }
    const std::string folder = _self->folder();
    if (!stay) {
        unlink((folder + STAYS).c_str());
        return;
    }
    mkdir((std::string(flash_files::ROOT) + "/data").c_str(), 0775);
    mkdir(folder.c_str(), 0775);
    if (FILE *file = fopen((folder + STAYS).c_str(), "wb")) {
        fclose(file);
    }
}

void HostedApp::start_again()
{
    const std::string folder = bos_self_t(id()).folder();
    unlink((folder + STARTING).c_str());        // It crashed, or the device was switched off too soon
    if (rename((folder + STAYS).c_str(), (folder + STARTING).c_str()) != 0) {
        return;
    }
    _started_again = lv_tick_get() | 1;
    if (const char *error = load()) {
        ESP_LOGW(TAG, "%s: %s", id().c_str(), error);
        _started_again = 0;
        unlink((folder + STARTING).c_str());
        return;
    }
}

bool HostedApp::end()
{
    if (_program && _open && !_front && !busy()) {
        notifyCoreClosed();
    }
    return !_program || (!_open && _screens == 0 && !busy());
}

bool HostedApp::unload()
{
    if (!_program) {
        return true;
    }
    if (_open || _screens > 0 || busy()) {
        return false;
    }
    stay(false);
    lv_timer_delete(_timer);
    _timer = nullptr;
    _program.reset();
    _self.reset();
    return true;
}

bool HostedApp::show()
{
    if (_front) {
        return true;
    }
    if (voice::status().state != voice::State::Idle) {
        return false;
    }
    for (const HostedApp *other : s_apps) {
        if (other != this && other->busy()) {
            return false;
        }
    }
    esp_brookesia::systems::base::Context::AppEventData event = {
        .id = getId(), .type = esp_brookesia::systems::base::Context::AppEventType::START, .data = nullptr,
    };
    return s_phone->sendAppEvent(&event);
}

void HostedApp::leave()
{
    if (_front) {
        notifyCoreClosed();
    }
}

HostedApp *find(const bos_self_t *self)
{
    for (HostedApp *hosted : s_apps) {
        if (hosted->self() == self) {
            return hosted;
        }
    }
    return nullptr;
}

void add(std::unique_ptr<Face> face)
{
    auto *hosted = new HostedApp(std::move(face));
    s_apps.push_back(hosted);       // First, as the home screen asks for its id
    if (s_phone->installApp(hosted) < 0) {
        ESP_LOGE(TAG, "%s could not be added to the home screen", hosted->id().c_str());
        s_apps.pop_back();
    }
}

std::vector<std::string> folders()
{
    std::vector<std::string> found;
    if (DIR *dir = opendir(apps_folder().c_str())) {
        while (const dirent *entry = readdir(dir)) {
            if (entry->d_type == DT_DIR && strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
                found.push_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    std::sort(found.begin(), found.end());
    return found;
}

void remove_folder(const std::string &path)
{
    std::vector<std::pair<std::string, bool>> inside;
    if (DIR *dir = opendir(path.c_str())) {
        while (const dirent *entry = readdir(dir)) {
            if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
                inside.emplace_back(path + "/" + entry->d_name, entry->d_type == DT_DIR);
            }
        }
        closedir(dir);
    }
    for (const auto &[name, is_folder] : inside) {
        is_folder ? remove_folder(name) : static_cast<void>(unlink(name.c_str()));
    }
    rmdir(path.c_str());
}

// The new version in place of the old one, or why not
std::optional<Package> take_over(const std::string &id, const char *&error)
{
    const std::string incoming = apps_folder() + "/" + INCOMING + id, folder = apps_folder() + "/" + id;
    const auto package = Package::open(incoming, id, error);
    if (!package) {
        return std::nullopt;
    }
    error = "The app did not arrive in one piece.";
    if (!package->complete_and_clean()) {
        return std::nullopt;
    }
    // Another store must not take over an app and its settings just by using the same name
    const char *ignored;
    const auto before = Package::open(folder, id, ignored);
    if (before && before->signer != package->signer) {
        error = "Another store's app has this name. Remove that one first.";
        return std::nullopt;
    }
    // If the power goes here, start() finishes this
    remove_folder(folder);
    if (rename(incoming.c_str(), folder.c_str()) != 0) {
        error = "The app could not be saved.";
        return std::nullopt;
    }
    return Package::open(folder, id, error);
}

} // namespace

int api()
{
    return BOS_API;
}

bool valid_id(const std::string &id)
{
    return !id.empty() && id.size() <= 32 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

void start(Phone &phone)
{
    s_phone = &phone;
    stores::load();
    const char *error;
    for (const std::string &name : folders()) {
        if (name.starts_with(INCOMING)) {
            const std::string id = name.substr(strlen(INCOMING));
            if (!valid_id(id) || !take_over(id, error)) {
                remove_folder(apps_folder() + "/" + name);      // Interrupted while it was sent
            }
        }
    }
    for (const std::string &id : folders()) {
        if (const auto package = Package::open(apps_folder() + "/" + id, id, error)) {
            ESP_LOGI(TAG, "Found %s %s", id.c_str(), package->version.c_str());
            add(std::make_unique<Face>(*package));
        } else {
            ESP_LOGW(TAG, "%s: %s", id.c_str(), error);
        }
    }
    for (HostedApp *hosted : s_apps) {
        hosted->start_again();
    }
}

const char *busy()
{
    static std::string s_reason;        // The app may be gone by the time this is read
    const char *reason = nullptr;
    board_display_lock(-1);
    for (const HostedApp *hosted : s_apps) {
        if (const char *why = hosted->busy()) {
            s_reason = why;
            reason = s_reason.c_str();
            break;
        }
    }
    board_display_unlock();
    return reason;
}

std::map<std::string, std::string> installed()
{
    std::map<std::string, std::string> found;
    const char *error;
    for (const std::string &id : folders()) {
        if (const auto package = valid_id(id) ? Package::open(apps_folder() + "/" + id, id, error) : std::nullopt) {
            found[id] = package->digest;
        }
    }
    return found;
}

std::map<std::string, Installed> apps()
{
    std::map<std::string, Installed> found;
    for (const std::string &id : folders()) {
        if (!valid_id(id)) {
            continue;
        }
        const char *error;
        const std::string folder = apps_folder() + "/" + id;
        if (const auto package = Package::open(folder, id, error)) {
            found[id] = {.name = package->name, .version = package->version, .signer = package->signer, .problem = {}};
        } else {
            found[id] = {.name = id, .version = {}, .signer = Package::signer_of(folder), .problem = error};
        }
    }
    return found;
}

std::string id_of(int launcher_id)
{
    for (const HostedApp *hosted : s_apps) {
        if (hosted->getId() == launcher_id) {
            return hosted->id();
        }
    }
    return "";
}

const char *remove(const std::string &id)
{
    std::lock_guard<std::mutex> changing(s_changing);
    // It may only have been left with Home. Its screen is deleted a moment after it closes.
    for (int i = 0; i < 20; i++) {
        board_display_lock(-1);
        bool ready = true;
        for (HostedApp *hosted : s_apps) {
            ready = ready && (hosted->id() != id || hosted->end());
        }
        board_display_unlock();
        if (ready) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    board_display_lock(-1);
    const auto found = std::find_if(s_apps.begin(), s_apps.end(), [&](const HostedApp *hosted) { return hosted->id() == id; });
    HostedApp *hosted = found != s_apps.end() ? *found : nullptr;
    if (hosted && !hosted->unload()) {
        board_display_unlock();
        return "It is busy. Stop what it is doing, then try again.";
    }
    if (hosted) {
        s_apps.erase(found);
        s_phone->uninstallApp(hosted);
        delete hosted;
    }
    board_display_unlock();
    remove_folder(apps_folder() + "/" + id);
    const std::string data = std::string(flash_files::ROOT) + "/data/" + id;
    unlink((data + STAYS).c_str());
    ESP_LOGI(TAG, "Removed %s", id.c_str());
    return nullptr;
}

std::string make_incoming(const std::string &id)
{
    const std::string folder = apps_folder() + "/" + INCOMING + id;
    remove_folder(folder);
    mkdir(apps_folder().c_str(), 0775);
    mkdir(folder.c_str(), 0775);
    return folder;
}

std::string incoming_signer(const std::string &id)
{
    return Package::signer_of(apps_folder() + "/" + INCOMING + id);
}

std::string stranger(const std::string &id)
{
    const std::string signer = Package::signer_of(apps_folder() + "/" + INCOMING + id);
    return stores::trusted(signer) ? "" : signer;
}

const char *install(const std::string &id)
{
    std::lock_guard<std::mutex> changing(s_changing);
    const char *error;
    const auto package = take_over(id, error);
    if (!package) {
        remove_folder(apps_folder() + "/" + INCOMING + id);
        return error;
    }
    auto face = std::make_unique<Face>(*package);
    board_display_lock(-1);
    const auto old = std::find_if(s_apps.begin(), s_apps.end(), [&](const HostedApp *hosted) { return hosted->id() == id; });
    if (old == s_apps.end()) {
        add(std::move(face));
    } else {
        (*old)->updated(*face);
    }
    board_display_unlock();
    ESP_LOGI(TAG, "Installed %s %s", id.c_str(), package->version.c_str());
    return nullptr;
}

} // namespace app_host

// While start() of an app runs, it is already in the list
void bos_stay(bos_self_t *self, bool stay)
{
    if (app_host::HostedApp *hosted = app_host::find(self)) {
        hosted->stay(stay);
    }
}

bool bos_show(bos_self_t *self)
{
    app_host::HostedApp *hosted = app_host::find(self);
    return hosted && hosted->show();
}

void bos_leave(bos_self_t *self)
{
    if (app_host::HostedApp *hosted = app_host::find(self)) {
        hosted->leave();
    }
}
