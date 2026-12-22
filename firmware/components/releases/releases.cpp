#include "releases.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <dirent.h>
#include <map>
#include <mutex>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "app_host.hpp"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "flash_files.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "github.hpp"
#include "host_link.hpp"
#include "notice.hpp"
#include "release.hpp"
#include "sdkconfig.h"
#include "stores.hpp"
#include "updater.hpp"
#include "wifi_service.h"

namespace releases {

namespace notice = host_link::notice;

static const char *TAG = "releases";
static constexpr const char *SOURCE = CONFIG_BONOBOS_UPDATES;
static constexpr const char *BRANCH = "firmware";
static constexpr const char *INCOMING = "/incoming.tmp";
static constexpr size_t MAX_INDEX = 16 * 1024, MAX_SIGNATURE = 64 * 1024, MAX_FILE = 4 * 1024 * 1024, MAX_NOTES = 600;
static constexpr size_t BLOCK = 4096, SPARE_SPACE = 256 * 1024, SPARE_MEMORY = 1024 * 1024;
static constexpr int DOWNLOADED_PERCENT = 70;               // Saving is the rest
static constexpr int RESTART_MS = 1500;
static constexpr int64_t MINUTE = 60LL * 1000 * 1000;
static constexpr int64_t FIRST_CHECK = 3 * MINUTE, LOOK_EVERY = MINUTE, CHECK_EVERY = 24 * 60 * MINUTE, RETRY = 60 * MINUTE;

static const char *const UNREACHABLE = "Updates can't be reached right now.";
static const char *const LOST = "The download didn't finish. Try again.";
static const char *const CHANGED = "The update is just being published. Try again in a few minutes.";
static const char *const CANCELLED = "";                    // By the person, who knows

static std::mutex s_mutex;
static State s_state;
static std::atomic<int> s_revision;
static std::atomic<int64_t> s_next_check = FIRST_CHECK;
static std::function<const char *()> s_busy;

static void change(const std::function<void(State &)> &how)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        how(s_state);
    }
    s_revision++;
}

State state()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_state;
}

int revision()
{
    return s_revision;
}

static github::Reply fetch(const std::string &path, size_t max_size, const github::Progress &progress = nullptr)
{
    const std::string full = std::string(updater::board()) + "/" + path;
    return is_address(SOURCE) ? github::url(SOURCE, full, max_size, progress) : github::file(SOURCE, BRANCH, full, max_size, progress);
}

// ---- Checking ----

static std::string text_of(const cJSON *in, const char *name)
{
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(in, name));
    return text ? text : "";
}

static const char *look(State &found)
{
    const github::Reply reply = fetch("index.json", MAX_INDEX);
    if (reply.status == 404 || reply.status == 401 || reply.status == 403) {
        return "There are no updates for this device yet.";
    }
    if (reply.status != 200) {
        return UNREACHABLE;
    }
    cJSON *json = cJSON_ParseWithLength(reply.body.data(), reply.body.size());
    const cJSON *format = cJSON_GetObjectItem(json, "format"), *size = cJSON_GetObjectItem(json, "size");
    const char *problem = nullptr;
    if (!cJSON_IsNumber(format) || format->valueint != 1) {
        problem = "The next update has to come from a computer.";
    } else if (text_of(json, "key") != stores::own_key()) {
        problem = "These updates are signed by someone else, so this device can't take them.";
    } else if (newer(text_of(json, "version"), esp_app_get_description()->version)) {
        found.version = text_of(json, "version");
        found.notes = text_of(json, "notes").substr(0, MAX_NOTES);
        found.size = cJSON_IsNumber(size) ? size->valueint : 0;
    }
    cJSON_Delete(json);
    return problem;
}

static void do_check()
{
    change([](State &state) { state.checking = true; });
    State found;
    const char *problem = look(found);
    ESP_LOGI(TAG, "%s", problem ? problem : found.version.empty() ? "This is the newest version" : found.version.c_str());
    change([&](State &state) {
        state.checking = false;
        state.checked = true;
        state.problem = problem ? problem : "";
        if (!problem) {
            state.version = found.version;
            state.notes = found.notes;
            state.size = found.size;
        }
    });
    s_next_check = esp_timer_get_time() + (problem == UNREACHABLE ? RETRY : CHECK_EVERY);
}

// ---- Installing ----

static std::string on_flash(const std::string &path)
{
    return std::string(flash_files::ROOT) + "/" + path;
}

static bool save(const std::string &path, const std::string &data)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1)) {
        mkdir(on_flash(path.substr(0, at)).c_str(), 0775);
    }
    const std::string incoming = std::string(flash_files::ROOT) + INCOMING;
    FILE *file = fopen(incoming.c_str(), "wb");
    bool saved = file;
    for (size_t at = 0; at < data.size() && saved; at += BLOCK) {
        const size_t size = std::min(BLOCK, data.size() - at);
        saved = fwrite(data.data() + at, 1, size, file) == size;
        vTaskDelay(1);                  // Writing flash stops the screen for a moment each time
    }
    if (file) {
        saved = fclose(file) == 0 && saved;
    }
    if (!saved || rename(incoming.c_str(), on_flash(path).c_str()) != 0) {
        unlink(incoming.c_str());
        return false;
    }
    return true;
}

// Every file in a folder and the ones in it, by their path on the flash
static void list_files(const std::string &folder, std::vector<std::string> &all)
{
    DIR *dir = opendir(on_flash(folder).c_str());
    if (!dir) {
        return;
    }
    while (const dirent *entry = readdir(dir)) {
        const std::string path = folder + "/" + entry->d_name;
        if (entry->d_name[0] == '.') {
            continue;
        }
        if (entry->d_type == DT_DIR) {
            list_files(path, all);
        } else {
            all.push_back(path);
        }
    }
    closedir(dir);
}

static void remove_others(const Release &release)
{
    std::vector<std::string> here;
    for (const char *folder : {"fonts", "licenses"}) {
        list_files(folder, here);
    }
    for (const std::string &path : here) {
        const bool wanted = std::any_of(release.files.begin(), release.files.end(), [&](const File &file) { return file.path == path; });
        if (!wanted && replaceable(path)) {
            ESP_LOGI(TAG, "Removing %s", path.c_str());
            unlink(on_flash(path).c_str());
            rmdir(on_flash(path.substr(0, path.rfind('/'))).c_str());       // Only if that was the last one in it
        }
    }
}

static bool cancelled()
{
    return notice::answer() == notice::Answer::No;
}

// Nothing on the device changes before all of it is here and right
static const char *fetch_and_save(const std::string &version, int size)
{
    const std::string text = "Installing " + version + ". Keep the device switched on.";
    int shown = -1;
    const auto show = [&](int percent, bool can_stop) {
        if (percent != shown) {
            shown = percent;
            notice::show({.kind = notice::Kind::Working, .title = "Updating", .text = text, .percent = percent, .can_stop = can_stop});
        }
        return !can_stop || !cancelled();
    };
    show(0, true);

    const github::Reply signature = fetch("signature", MAX_SIGNATURE);
    if (signature.status != 200) {
        return LOST;
    }
    const auto list = app_host::read_signed_list(signature.body);
    if (!list || list->signer != stores::own_key()) {
        return "It isn't signed with this device's key.";
    }
    const auto release = read_list(list->text, updater::board());
    if (!release) {
        return "It isn't for this device.";
    }

    size_t done = 0;
    const auto progress = [&](size_t got) {
        return show(size > 0 ? std::min<int>(DOWNLOADED_PERCENT - 1, static_cast<int64_t>(DOWNLOADED_PERCENT) * (done + got) / size) : 0, true);
    };
    std::map<std::string, std::string> files;
    size_t files_size = 0;
    for (const File &file : release->files) {
        const auto here = app_host::read_whole_file(on_flash(file.path), MAX_FILE);
        if (here && app_host::sha256_hex(*here) == file.hash) {
            continue;
        }
        github::Reply reply = fetch("files/" + file.path, MAX_FILE, progress);
        if (cancelled()) {
            return CANCELLED;
        }
        if (reply.status != 200) {
            return LOST;
        }
        if (app_host::sha256_hex(reply.body) != file.hash) {
            return CHANGED;
        }
        files_size += reply.body.size();
        done += reply.body.size();
        files[file.path] = std::move(reply.body);
    }
    size_t total = 0, used = 0;
    esp_littlefs_info("apps", &total, &used);
    if (total - used < files_size + SPARE_SPACE) {
        return "There is no room for it. Remove an app first.";
    }
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < updater::max_size() + SPARE_MEMORY) {
        return "There isn't enough memory for it. Close some apps, or restart the device and try again.";
    }
    const github::Reply firmware = fetch("bonobos.bin", updater::max_size(), progress);
    if (cancelled()) {
        return CANCELLED;
    }
    if (firmware.status != 200) {
        return LOST;
    }
    if (app_host::sha256_hex(firmware.body) != release->firmware.hash) {
        return CHANGED;
    }
    const auto *image = reinterpret_cast<const uint8_t *>(firmware.body.data());
    // The index isn't signed, so this is what counts: an old release can't be passed off as a new one
    if (updater::version_of(image, firmware.body.size()) != version || !newer(version, esp_app_get_description()->version)) {
        return CHANGED;
    }
    if (updater::board_of(image, firmware.body.size()) != updater::board()) {
        return "It isn't for this device.";
    }

    const char *error = updater::save(image, firmware.body.size(), [&](int percent) {
        return show(DOWNLOADED_PERCENT + (100 - DOWNLOADED_PERCENT) * percent / 100, percent < 100);
    });
    if (error) {
        return cancelled() ? CANCELLED : error;
    }
    // The new firmware is what needs these. Should it not work, the old one can do with them as well.
    for (const auto &[path, data] : files) {
        if (!save(path, data)) {
            ESP_LOGE(TAG, "%s could not be saved", path.c_str());
        }
    }
    remove_others(*release);
    return nullptr;
}

static void do_install()
{
    const State wanted = state();
    if (wanted.version.empty()) {
        return;
    }
    const char *error = s_busy();
    if (!error && !host_link::claim()) {
        error = "A computer is using the device.";
    }
    if (error) {
        change([&](State &state) { state.problem = error; });
        return;
    }
    change([](State &state) { state.problem.clear(); });
    error = fetch_and_save(wanted.version, wanted.size);
    if (!error) {
        ESP_LOGI(TAG, "Installed %s", wanted.version.c_str());
        notice::show({.kind = notice::Kind::Working, .title = "Restarting", .text = "Back in a few seconds."});
        vTaskDelay(pdMS_TO_TICKS(RESTART_MS));
        esp_restart();
    }
    if (error == CANCELLED) {
        notice::hide();
    } else {
        ESP_LOGW(TAG, "%s", error);
        notice::show({.kind = notice::Kind::Problem, .title = "Not updated", .text = error});
    }
    change([&](State &state) { state.problem = error; });
    host_link::release();
}

void check()
{
    if (state().available) {
        github::later(do_check);
    }
}

void install()
{
    github::later(do_install);
}

void start(std::function<const char *()> busy)
{
    s_busy = std::move(busy);
    if (!is_repository(SOURCE) && !is_address(SOURCE)) {
        return;
    }
    change([](State &state) { state.available = true; });
    github::on_access_changed(check);
    esp_timer_create_args_t args = {};
    args.name = "releases";
    args.callback = [](void *) {
        wifi_service_info_t wifi = {};
        wifi_service_get_info(&wifi);
        const int64_t now = esp_timer_get_time();
        if (wifi.state == WIFI_SERVICE_CONNECTED && now > s_next_check) {
            s_next_check = now + CHECK_EVERY;
            check();
        }
    };
    esp_timer_handle_t timer;
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        esp_timer_start_periodic(timer, LOOK_EVERY);
    }
}

} // namespace releases
