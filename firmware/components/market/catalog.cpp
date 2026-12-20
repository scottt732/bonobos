#include "catalog.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <sys/stat.h>

#include "app_host.hpp"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "os_config.hpp"
#include "stores.hpp"
#include "wifi_service.h"

namespace catalog {

static const char *TAG = "market";
// A GitHub App that only reads the repositories someone picks for it. Not a secret. Without it, no private stores.
static constexpr const char *CLIENT_ID = "Iv23liyMq4KgS4qoWqDP";
static constexpr const char *AUTOMATIC = "update_apps";
static constexpr const char *NVS_SPACE = "market";
static constexpr uint32_t STACK = 12 * 1024;                // TLS needs most of it, and flash needs it in internal RAM
static constexpr size_t MAX_INDEX = 256 * 1024, MAX_SIGNATURE = 64 * 1024, MAX_FILE = 4 * 1024 * 1024;
static constexpr size_t MAX_REPLY = 16 * 1024, BLOCK = 4096, HASH_CHARS = 64;
static constexpr int TRIES = 4, TIMEOUT_MS = 8000;
static constexpr int64_t SECOND = 1000 * 1000, MINUTE = 60 * SECOND;
static constexpr int64_t FIRST_CHECK = 2 * MINUTE, LOOK_EVERY = MINUTE, CHECK_EVERY = 24 * 60 * MINUTE;

static std::mutex s_mutex;                                  // For everything down to s_running
static State s_state;
static SignIn s_sign_in;
static std::string s_token, s_refresh;
static std::deque<std::function<void()>> s_jobs;
static bool s_running;
static std::atomic<int> s_revision;
static std::atomic<bool> s_stop_sign_in;
static std::atomic<int64_t> s_last_check;
static esp_timer_handle_t s_timer;

// ---- State ----

static void change(const std::function<void(State &)> &how)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        how(s_state);
    }
    s_revision++;
}

static void change_sign_in(SignIn to)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_sign_in = std::move(to);
    }
    s_revision++;
}

int revision()
{
    return s_revision;
}

State state()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_state;
}

SignIn sign_in()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_sign_in;
}

static std::array<int, 3> numbers(const std::string &version)
{
    std::array<int, 3> n = {};
    sscanf(version.c_str(), "%d.%d.%d", &n[0], &n[1], &n[2]);
    return n;
}

bool Item::newer() const
{
    return !version.empty() && !installed.empty() && !other_store && numbers(version) > numbers(installed);
}

// ---- The task ----

static void work(void *)
{
    while (true) {
        std::function<void()> job;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if (s_jobs.empty()) {
                s_running = false;
                break;
            }
            job = std::move(s_jobs.front());
            s_jobs.pop_front();
        }
        job();
    }
    vTaskDelete(nullptr);
}

static void later(std::function<void()> job)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_jobs.push_back(std::move(job));
    if (!s_running) {
        s_running = xTaskCreatePinnedToCore(work, "market", STACK, nullptr, 3, nullptr, 0) == pdPASS;
        if (!s_running) {
            ESP_LOGE(TAG, "No memory to start");        // The job waits for the next one
        }
    }
}

// ---- Internet ----

struct Reply {
    int status = 0;                 // 0 when there was no answer
    std::string body;
};

static Reply request(const std::string &url, const std::string &token, const std::string *form, size_t max_size,
                     const std::function<void(size_t)> &progress)
{
    Reply reply;
    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.timeout_ms = TIMEOUT_MS;
    config.buffer_size = 4096;
    config.buffer_size_tx = 2048;
    config.user_agent = "BonobOS";
    config.method = form ? HTTP_METHOD_POST : HTTP_METHOD_GET;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return reply;
    }
    if (form) {
        esp_http_client_set_header(client, "Accept", "application/json");
        esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    } else if (!token.empty()) {
        esp_http_client_set_header(client, "Accept", "application/vnd.github.raw+json");
        esp_http_client_set_header(client, "Authorization", ("Bearer " + token).c_str());
    }
    if (esp_http_client_open(client, form ? static_cast<int>(form->size()) : 0) == ESP_OK &&
            (!form || esp_http_client_write(client, form->data(), static_cast<int>(form->size())) == static_cast<int>(form->size()))) {
        const int64_t announced = esp_http_client_fetch_headers(client);
        const int status = esp_http_client_get_status_code(client);
        if (announced >= 0 && announced <= static_cast<int64_t>(max_size)) {
            char piece[1024];
            int got;
            while ((got = esp_http_client_read(client, piece, sizeof(piece))) > 0 && reply.body.size() + got <= max_size) {
                reply.body.append(piece, got);
                if (progress) {
                    progress(reply.body.size());
                }
            }
            if (got == 0 && esp_http_client_is_complete_data_received(client)) {
                reply.status = status;
            }
        }
    }
    esp_http_client_cleanup(client);
    return reply;
}

static Reply persistent(const std::string &url, const std::string &token, const std::string *form, size_t max_size,
                        const std::function<void(size_t)> &progress = nullptr)
{
    Reply reply;
    for (int i = 0; i < TRIES; i++) {
        reply = request(url, token, form, max_size, progress);
        if (reply.status != 0 && reply.status < 500) {
            break;
        }
        ESP_LOGW(TAG, "Trying again");
        vTaskDelay(pdMS_TO_TICKS(500 << i));
    }
    return reply;
}

static std::string text_of(const cJSON *in, const char *name)
{
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(in, name));
    return text ? text : "";
}

static int number_of(const cJSON *in, const char *name)
{
    const cJSON *number = cJSON_GetObjectItem(in, name);
    return cJSON_IsNumber(number) ? number->valueint : 0;
}

// ---- Private stores ----

static void keep_tokens(const std::string &token, const std::string &refresh)
{
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_token = token;
        s_refresh = refresh;
    }
    nvs_handle_t nvs;
    if (nvs_open(NVS_SPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_str(nvs, "token", token.c_str());
        nvs_set_str(nvs, "refresh", refresh.c_str());
        nvs_commit(nvs);
        nvs_close(nvs);
    }
}

static std::string read_token(nvs_handle_t nvs, const char *name)
{
    size_t size = 0;
    if (nvs_get_str(nvs, name, nullptr, &size) != ESP_OK || size < 2) {
        return "";
    }
    std::string text(size, '\0');
    nvs_get_str(nvs, name, text.data(), &size);
    text.resize(size - 1);
    return text;
}

static std::string token()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_token;
}

bool can_sign_in()
{
    return CLIENT_ID[0] != '\0';
}

bool signed_in()
{
    return !token().empty();
}

void sign_out()
{
    later([] {
        keep_tokens("", "");
        check();
    });
}

// Tokens are only good for some hours
static bool renew()
{
    std::string refresh;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        refresh = s_refresh;
    }
    if (refresh.empty()) {
        return false;
    }
    const std::string form = std::string("client_id=") + CLIENT_ID + "&grant_type=refresh_token&refresh_token=" + refresh;
    const Reply reply = request("https://github.com/login/oauth/access_token", "", &form, MAX_REPLY, nullptr);
    cJSON *json = cJSON_ParseWithLength(reply.body.data(), reply.body.size());
    const std::string token = text_of(json, "access_token"), next = text_of(json, "refresh_token");
    const bool refused = reply.status == 200 && !text_of(json, "error").empty();
    cJSON_Delete(json);
    if (!token.empty()) {
        keep_tokens(token, next);
        return true;
    }
    if (refused) {
        keep_tokens("", "");
    }
    return false;
}

static void do_sign_in()
{
    change_sign_in({.step = SignIn::Step::Starting});
    const std::string client = std::string("client_id=") + CLIENT_ID;
    const Reply reply = persistent("https://github.com/login/device/code", "", &client, MAX_REPLY);
    cJSON *json = cJSON_ParseWithLength(reply.body.data(), reply.body.size());
    const std::string device = text_of(json, "device_code"), code = text_of(json, "user_code");
    const std::string address = text_of(json, "verification_uri");
    int every = std::max(number_of(json, "interval"), 5);
    const int64_t until = esp_timer_get_time() + number_of(json, "expires_in") * SECOND;
    cJSON_Delete(json);
    if (device.empty() || code.empty() || address.empty()) {
        change_sign_in({.step = SignIn::Step::Failed, .error = "GitHub can't be reached. Try again later."});
        return;
    }
    change_sign_in({.step = SignIn::Step::Waiting, .code = code, .address = address});
    const std::string form = client + "&device_code=" + device + "&grant_type=urn:ietf:params:oauth:grant-type:device_code";
    std::string error = "The code is no longer valid. Try again.";
    while (esp_timer_get_time() < until) {
        for (int i = 0; i < every * 5 && !s_stop_sign_in; i++) {
            vTaskDelay(pdMS_TO_TICKS(200));
        }
        if (s_stop_sign_in) {
            change_sign_in({});
            return;
        }
        const Reply answer = request("https://github.com/login/oauth/access_token", "", &form, MAX_REPLY, nullptr);
        json = cJSON_ParseWithLength(answer.body.data(), answer.body.size());
        const std::string token = text_of(json, "access_token"), refresh = text_of(json, "refresh_token");
        const std::string problem = text_of(json, "error");
        cJSON_Delete(json);
        if (!token.empty()) {
            keep_tokens(token, refresh);
            change_sign_in({.step = SignIn::Step::Done});
            check();
            return;
        }
        if (problem == "slow_down") {
            every += 5;
        } else if (problem == "access_denied") {
            error = "It was not allowed on GitHub.";
            break;
        } else if (!problem.empty() && problem != "authorization_pending") {
            break;
        }
    }
    change_sign_in({.step = SignIn::Step::Failed, .error = error});
}

void start_sign_in()
{
    s_stop_sign_in = false;
    if (can_sign_in()) {
        later(do_sign_in);
    }
}

void stop_sign_in()
{
    s_stop_sign_in = true;
}

// ---- Stores ----

static std::string escaped(const std::string &path)
{
    std::string out;
    char code[4];
    for (const unsigned char c : path) {
        if (isalnum(c) || strchr("-_./~", c)) {
            out += static_cast<char>(c);
        } else {
            snprintf(code, sizeof(code), "%%%02X", c);
            out += code;
        }
    }
    return out;
}

// A file on the branch `store`. Public ones come from where there is no limit on how many one may ask for.
static Reply file_of(const std::string &repository, const std::string &path, size_t max_size,
                     const std::function<void(size_t)> &progress = nullptr)
{
    static std::map<std::string, bool> s_private;       // Only used on this task
    if (!s_private[repository]) {
        Reply reply = persistent("https://raw.githubusercontent.com/" + repository + "/store/" + escaped(path), "", nullptr,
                                 max_size, progress);
        if (reply.status != 404 || !signed_in()) {
            return reply;
        }
    }
    const std::string url = "https://api.github.com/repos/" + repository + "/contents/" + escaped(path) + "?ref=store";
    Reply reply = persistent(url, token(), nullptr, max_size, progress);
    if (reply.status == 401 && renew()) {
        reply = persistent(url, token(), nullptr, max_size, progress);
    }
    s_private[repository] = reply.status == 200;
    return reply;
}

// What is on the device, in the list
static void fill_installed(State &state, const std::map<std::string, app_host::Installed> &installed)
{
    std::erase_if(state.items, [](const Item &item) { return item.version.empty(); });        // Added again below
    for (Item &item : state.items) {
        const auto found = installed.find(item.id);
        item.installed = found == installed.end() ? "" : found->second.version;
        item.other_store = found != installed.end() && !item.version.empty() && found->second.signer != item.store;
    }
    for (const auto &[id, app] : installed) {
        const bool listed = std::any_of(state.items.begin(), state.items.end(), [&](const Item &item) {
            return item.id == id && !item.other_store;
        });
        if (!listed) {
            state.items.push_back({.id = id, .name = app.name, .description = {}, .version = {}, .installed = app.version,
                                   .store = app.signer});
        }
    }
}

static void refresh_installed()
{
    const auto installed = app_host::apps();
    change([&](State &state) { fill_installed(state, installed); });
}

static const char *read_index(const stores::Store &store, std::vector<Item> &items, bool &sign_in)
{
    const Reply reply = file_of(store.repository, "index.json", MAX_INDEX);
    if (reply.status == 404 || reply.status == 401 || reply.status == 403) {
        sign_in = !signed_in();
        return sign_in ? "It is private, or has no apps yet." : "The BonobOS app on GitHub can't read it. Install it on this repository.";
    }
    if (reply.status != 200) {
        return "It can't be reached right now.";
    }
    cJSON *json = cJSON_ParseWithLength(reply.body.data(), reply.body.size());
    const char *problem = nullptr;
    if (number_of(json, "format") != 1) {
        problem = "It needs newer firmware.";
    } else if (text_of(json, "key") != store.key) {
        problem = "Its key changed, so its apps can't be trusted.";
    } else {
        const cJSON *app;
        cJSON_ArrayForEach(app, cJSON_GetObjectItem(json, "apps")) {
            Item item = {.id = text_of(app, "id"), .name = text_of(app, "name"), .description = text_of(app, "description"),
                         .version = text_of(app, "version"), .installed = {}, .api = number_of(app, "api"),
                         .size = number_of(app, "size"), .store = store.key};
            if (app_host::valid_id(item.id) && !item.name.empty() && !item.version.empty()) {
                items.push_back(std::move(item));
            }
        }
    }
    cJSON_Delete(json);
    return problem;
}

static std::vector<Store> known_stores(const std::vector<Store> &before)
{
    std::vector<Store> all;
    for (const stores::Store &store : stores::list()) {
        Store shown = {.key = store.key, .name = store.name, .repository = store.repository, .problem = {},
                       .official = all.empty()};
        for (const Store &old : before) {
            if (old.key == store.key) {
                shown.problem = old.problem;
                shown.sign_in = old.sign_in;
            }
        }
        all.push_back(std::move(shown));
    }
    return all;
}

static void do_check()
{
    change([](State &state) {
        state.checking = true;
        state.stores = known_stores(state.stores);
    });
    for (const stores::Store &store : stores::list()) {
        std::vector<Item> items;
        bool sign_in = false;
        const char *problem = store.repository.empty() ? "Only a computer can install its apps."
                                                       : read_index(store, items, sign_in);
        if (problem) {
            ESP_LOGW(TAG, "%s: %s", store.name.c_str(), problem);
        }
        change([&](State &state) {
            for (Store &shown : state.stores) {
                if (shown.key == store.key) {
                    shown.problem = problem ? problem : "";
                    shown.sign_in = sign_in;
                }
            }
            if (!problem) {
                std::erase_if(state.items, [&](const Item &item) { return item.store == store.key; });
                state.items.insert(state.items.end(), items.begin(), items.end());
            }
        });
    }
    const auto installed = app_host::apps();
    change([&](State &state) {
        std::erase_if(state.items, [&](const Item &item) {          // Of stores that were forgotten
            return !item.version.empty() && std::none_of(state.stores.begin(), state.stores.end(), [&](const Store &store) {
                return store.key == item.store;
            });
        });
        fill_installed(state, installed);
        state.checking = false;
        state.checked = true;
    });
    s_last_check = esp_timer_get_time();
    ESP_LOGI(TAG, "Checked for apps");
}

// ---- Installing ----

static bool proper(const std::string &path)
{
    if (path.empty() || path.size() > 160) {
        return false;
    }
    for (size_t start = 0; start <= path.size();) {
        const size_t end = std::min(path.find('/', start), path.size());
        if (end == start || path[start] == '.') {
            return false;
        }
        start = end + 1;
    }
    return std::none_of(path.begin(), path.end(), [](unsigned char c) { return c < ' ' || c == '\\'; });
}

static bool save(const std::string &folder, const std::string &path, const std::string &data)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1)) {
        mkdir((folder + "/" + path.substr(0, at)).c_str(), 0775);
    }
    FILE *file = fopen((folder + "/" + path).c_str(), "wb");
    if (!file) {
        return false;
    }
    bool saved = true;
    for (size_t at = 0; at < data.size() && saved; at += BLOCK) {
        const size_t size = std::min(BLOCK, data.size() - at);
        saved = fwrite(data.data() + at, 1, size, file) == size;
        vTaskDelay(1);                  // Writing flash stops the screen for a moment each time
    }
    return fclose(file) == 0 && saved;
}

static const char *fetch(const Item &item, const std::string &repository)
{
    static const char *const LOST = "The download didn't finish. Try again.";
    static const char *const CHANGED = "The store is being updated. Try again in a few minutes.";
    static const char *const FULL = "There is no room for it.";
    const std::string source = "apps/" + item.id + "/";
    const Reply signature = file_of(repository, source + "signature", MAX_SIGNATURE);
    if (signature.status != 200 || signature.body.size() <= BLOCK) {
        return LOST;
    }
    const std::string folder = app_host::make_incoming(item.id);
    if (!save(folder, "signature", signature.body)) {
        return FULL;
    }
    if (app_host::incoming_signer(item.id) != item.store) {
        return "It isn't signed by this store.";
    }
    // Signed by the store, so the list of files is what it wanted to publish
    const std::string list = signature.body.substr(0, signature.body.find('\xff'));
    size_t done = 0;
    for (size_t at = list.find('\n') + 1, end; (end = list.find('\n', at)) != std::string::npos; at = end + 1) {
        const std::string hash = list.substr(at, HASH_CHARS), path = end > at + HASH_CHARS ? list.substr(at + HASH_CHARS + 1, end - at - HASH_CHARS - 1) : "";
        if (!proper(path) || done > MAX_FILE) {
            return "The app is damaged.";
        }
        int shown = -1;
        const Reply file = file_of(repository, source + path, MAX_FILE, [&](size_t size) {
            const int percent = item.size > 0 ? std::min<int>(99, 100LL * (done + size) / item.size) : 0;
            if (percent != shown) {
                shown = percent;
                change([&](State &state) { state.percent = percent; });
            }
        });
        if (file.status != 200) {
            return LOST;
        }
        if (app_host::sha256_hex(file.body) != hash) {
            return CHANGED;
        }
        if (!save(folder, path, file.body)) {
            return FULL;
        }
        done += file.body.size();
    }
    return app_host::install(item.id);
}

static void do_install(const std::string &id, const std::string &key)
{
    std::optional<Item> item;
    std::string repository;
    change([&](State &state) {
        for (const Item &found : state.items) {
            if (found.id == id && found.store == key && !found.version.empty()) {
                item = found;
            }
        }
        for (const Store &store : state.stores) {
            if (store.key == key) {
                repository = store.repository;
            }
        }
        state.busy_with = item ? id : "";
        state.percent = 0;
        state.failed.clear();
        state.error.clear();
    });
    if (!item) {
        return;
    }
    const char *error = item->api > app_host::api() ? "It needs newer firmware."
                        : item->other_store ? "An app of another store has this name. Remove that one first."
                        : fetch(*item, repository);
    if (error) {
        ESP_LOGW(TAG, "%s: %s", id.c_str(), error);
    }
    const auto installed = app_host::apps();
    change([&](State &state) {
        fill_installed(state, installed);
        state.busy_with.clear();
        state.failed = error ? id : "";
        state.error = error ? error : "";
    });
}

void check()
{
    later(do_check);
}

void install(const std::string &id, const std::string &store)
{
    later([=] { do_install(id, store); });
}

void update_all()
{
    later([] {
        const State now = state();
        for (const Item &item : now.items) {
            if (item.newer() && item.api <= app_host::api()) {
                do_install(item.id, item.store);
            }
        }
    });
}

void remove(const std::string &id, std::function<void(const char *error)> done)
{
    later([=] {
        const char *error = app_host::remove(id);
        change([&](State &state) {
            state.failed = error ? id : "";
            state.error = error ? error : "";
        });
        refresh_installed();
        if (done) {
            done(error);
        }
    });
}

void forget_store(const std::string &key)
{
    later([=] {
        stores::remove(key);
        do_check();
    });
}

// ---- By itself ----

bool automatic()
{
    return os_config::get(AUTOMATIC) == "1";
}

void set_automatic(bool on)
{
    os_config::set(AUTOMATIC, on ? "1" : "0");
}

void start()
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_SPACE, NVS_READONLY, &nvs) == ESP_OK) {
        s_token = read_token(nvs, "token");
        s_refresh = read_token(nvs, "refresh");
        nvs_close(nvs);
    }
    esp_timer_create_args_t args = {};
    args.name = "market";
    args.callback = [](void *) {
        wifi_service_info_t wifi = {};
        wifi_service_get_info(&wifi);
        const int64_t now = esp_timer_get_time();
        if (wifi.state == WIFI_SERVICE_CONNECTED && now > FIRST_CHECK &&
                (s_last_check == 0 || now - s_last_check > CHECK_EVERY)) {
            check();
            if (automatic()) {
                update_all();
            }
        }
    };
    if (esp_timer_create(&args, &s_timer) == ESP_OK) {
        esp_timer_start_periodic(s_timer, LOOK_EVERY);
    }
}

} // namespace catalog
