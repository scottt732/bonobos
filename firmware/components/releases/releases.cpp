#include "releases.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <mutex>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "app_host.hpp"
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
// While an update isn't certain: its signed list, and the files it replaced
static constexpr const char *KEPT = ".update", *KEPT_LIST = ".update/list", *KEPT_FILES = ".update/files";
static constexpr const char *INCOMING = ".update/incoming";
static constexpr size_t MAX_SIGNATURE = 64 * 1024, MAX_FILE = 4 * 1024 * 1024;
static constexpr size_t BLOCK = 4096, SPARE_SPACE = 256 * 1024, SPARE_MEMORY = 1024 * 1024;
static constexpr int DOWNLOADED_PERCENT = 70;               // Saving is the rest
static constexpr int RESTART_MS = 1500;
static constexpr int64_t MINUTE = 60LL * 1000 * 1000;
static constexpr int64_t FIRST_CHECK = 3 * MINUTE, LOOK_EVERY = MINUTE / 6, CHECK_EVERY = 24 * 60 * MINUTE, RETRY = 60 * MINUTE;

static const char *const UNREACHABLE = "Updates can't be reached right now.";
static const char *const LOST = "The download didn't finish. Try again.";
static const char *const CHANGED = "The update is just being published. Try again in a few minutes.";
static const char *const FULL = "There is no room for it. Remove an app first.";
static const char *const SETTLING = "The last update is still settling in. It takes a minute, or a few without Wi-Fi.";
static const char *const CANCELLED = "";                    // By the person, who knows

static std::mutex s_mutex;
static State s_state;
static std::atomic<int> s_revision;
static std::atomic<int64_t> s_next_check = FIRST_CHECK;
static std::function<const char *()> s_busy;
static std::atomic<bool> s_unfinished;                // This firmware is new, and what it replaced is still kept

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

// The signature covers everything that is said about a release
static const char *look(std::optional<Release> &found)
{
    const github::Reply reply = fetch("signature", MAX_SIGNATURE);
    if (reply.status == 404 || reply.status == 401 || reply.status == 403) {
        return "There are no updates for this device yet.";
    }
    if (reply.status != 200) {
        return UNREACHABLE;
    }
    const auto list = app_host::read_signed_list(reply.body);
    if (!list) {
        return "The update's signature is damaged.";
    }
    if (list->signer != stores::own_key()) {
        return "These updates are signed by someone else, so this device can't take them.";
    }
    found = read_list(list->text, updater::board());
    return found ? nullptr : "The next update has to come from a computer.";
}

static void do_check()
{
    change([](State &state) { state.checking = true; });
    std::optional<Release> found;
    const char *problem = look(found);
    if (found && !newer(found->version, esp_app_get_description()->version)) {
        found.reset();
    }
    ESP_LOGI(TAG, "%s", problem ? problem : found ? found->version.c_str() : "This is the newest version");
    change([&](State &state) {
        state.checking = false;
        state.checked = true;
        state.problem = problem ? problem : "";
        if (!problem) {
            state.version = found ? found->version : "";
            state.notes = found ? found->notes : "";
            state.size = found ? found->size : 0;
        }
    });
    s_next_check = esp_timer_get_time() + (problem == UNREACHABLE ? RETRY : CHECK_EVERY);
}

// ---- Installing ----

static std::string on_flash(const std::string &path)
{
    return std::string(flash_files::ROOT) + "/" + path;
}

static void make_folders(const std::string &path)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1)) {
        mkdir(on_flash(path.substr(0, at)).c_str(), 0775);
    }
}

static bool save(const std::string &path, const std::string &data)
{
    make_folders(path);
    const std::string incoming = on_flash(INCOMING);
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

static bool exists(const std::string &path)
{
    struct stat about;
    return stat(on_flash(path).c_str(), &about) == 0;
}

static bool move(const std::string &from, const std::string &to)
{
    make_folders(to);
    return rename(on_flash(from).c_str(), on_flash(to).c_str()) == 0;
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

static void remove(const std::string &path)
{
    unlink(on_flash(path).c_str());
    // A folder goes with the last thing in it
    for (size_t at = path.rfind('/'); at != std::string::npos && at > 0; at = path.rfind('/', at - 1)) {
        if (rmdir(on_flash(path.substr(0, at)).c_str()) != 0) {
            break;
        }
    }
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
            remove(path);
        }
    }
}

void forget_replaced()
{
    s_unfinished = false;
    std::vector<std::string> kept;
    list_files(KEPT, kept);
    for (const std::string &path : kept) {
        remove(path);
    }
}

static std::optional<Release> kept_release()
{
    const auto signature = app_host::read_whole_file(on_flash(KEPT_LIST), MAX_SIGNATURE);
    const auto list = signature ? app_host::read_signed_list(*signature) : std::nullopt;
    return list && list->signer == stores::own_key() ? read_list(list->text, updater::board()) : std::nullopt;
}

// The files are as before after this, apart from ones that are new and in nobody's way. Nothing else that somebody may have
// put in that folder gets out of it.
static void put_back()
{
    bool all = true;
    if (const auto release = kept_release()) {
        for (const File &file : release->files) {
            const std::string kept = std::string(KEPT_FILES) + "/" + file.path;
            if (exists(kept)) {
                const bool moved = move(kept, file.path);
                ESP_LOGW(TAG, "Putting back %s: %s", file.path.c_str(), moved ? "done" : "failed");
                all = all && moved;
            }
        }
    }
    if (all) {                  // Otherwise the next start tries again
        forget_replaced();
    }
}

void recover()
{
    if (!exists(KEPT)) {
        return;
    }
    const auto release = kept_release();
    if (release && release->version == esp_app_get_description()->version) {
        s_unfinished = true;
        return;
    }
    put_back();                 // It was interrupted, or the new firmware didn't get going
}

static void finish()
{
    if (const auto release = kept_release()) {
        remove_others(*release);
    }
    forget_replaced();
    ESP_LOGI(TAG, "The update is complete");
}

static bool cancelled()
{
    return notice::answer() == notice::Answer::No;
}

/*
 * Files go first, as the firmware that runs can do with the new ones too, and what they replace is kept until the new
 * firmware has shown that it works. So whatever happens, firmware and files fit each other after the next start.
 */
static const char *fetch_and_save()
{
    std::string text = "Keep the device switched on.";
    int shown = -1;
    const auto show = [&](int percent, bool can_stop) {
        if (percent != shown) {
            shown = percent;
            notice::show({.kind = notice::Kind::Working, .title = "Updating", .text = text, .percent = percent, .can_stop = can_stop});
        }
        return !can_stop || !cancelled();
    };
    show(0, true);
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < updater::max_size() + SPARE_MEMORY) {
        return "There isn't enough memory for it. Close some apps, or restart the device and try again.";
    }

    const github::Reply signature = fetch("signature", MAX_SIGNATURE);
    if (signature.status != 200) {
        return cancelled() ? CANCELLED : LOST;
    }
    const auto list = app_host::read_signed_list(signature.body);
    if (!list || list->signer != stores::own_key()) {
        return "It isn't signed with this device's key.";
    }
    const auto release = read_list(list->text, updater::board());
    if (!release || !newer(release->version, esp_app_get_description()->version)) {
        return "It isn't for this device.";
    }
    text = "Installing " + release->version + ". Keep the device switched on.";
    if (!save(KEPT_LIST, signature.body)) {
        return FULL;
    }

    size_t done = 0;
    const auto progress = [&](size_t got) {
        const int64_t part = static_cast<int64_t>(DOWNLOADED_PERCENT) * (done + got) / std::max(release->size, 1);
        return show(std::min<int>(DOWNLOADED_PERCENT - 1, part), true);
    };
    for (const File &file : release->files) {
        const auto here = app_host::read_whole_file(on_flash(file.path), MAX_FILE);
        if (here && app_host::sha256_hex(*here) == file.hash) {
            done += here->size();
            continue;
        }
        const github::Reply reply = fetch("files/" + file.path, MAX_FILE, progress);
        if (cancelled()) {
            return CANCELLED;
        }
        if (reply.status != 200) {
            return LOST;
        }
        if (app_host::sha256_hex(reply.body) != file.hash) {
            return CHANGED;
        }
        done += reply.body.size();
        size_t total = 0, used = 0;
        esp_littlefs_info("apps", &total, &used);
        if (total - used < reply.body.size() + SPARE_SPACE || (exists(file.path) && !move(file.path, std::string(KEPT_FILES) + "/" + file.path)) ||
                !save(file.path, reply.body)) {
            return FULL;
        }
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
    if (updater::version_of(image, firmware.body.size()) != release->version ||
            updater::board_of(image, firmware.body.size()) != updater::board()) {
        return "It isn't for this device.";
    }
    const char *error = updater::save(image, firmware.body.size(), [&](int percent) {
        return show(DOWNLOADED_PERCENT + (100 - DOWNLOADED_PERCENT) * percent / 100, percent < 100);
    });
    return error && cancelled() ? CANCELLED : error;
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
    error = s_unfinished ? SETTLING : fetch_and_save();
    if (!error) {
        ESP_LOGI(TAG, "Installed");
        notice::show({.kind = notice::Kind::Working, .title = "Restarting", .text = "Back in a few seconds."});
        vTaskDelay(pdMS_TO_TICKS(RESTART_MS));
        esp_restart();
    }
    if (error != SETTLING) {
        put_back();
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
    if (is_repository(SOURCE) || is_address(SOURCE)) {
        change([](State &state) { state.available = true; });
        github::on_access_changed(check);
    }
    esp_timer_create_args_t args = {};
    args.name = "releases";
    args.callback = [](void *) {
        if (s_unfinished && updater::confirmed()) {
            s_unfinished = false;
            github::later(finish);
        }
        wifi_service_info_t wifi = {};
        wifi_service_get_info(&wifi);
        const int64_t now = esp_timer_get_time();
        if ((wifi.state == WIFI_SERVICE_CONNECTED || host_link::shares_network()) && now > s_next_check) {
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
