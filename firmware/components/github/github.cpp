#include "github.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

namespace github {

static const char *TAG = "github";
// A GitHub App that only reads the repositories someone picks for it. Not a secret. Without it, nothing private.
static constexpr const char *CLIENT_ID = "Iv23liyMq4KgS4qoWqDP";
static constexpr const char *NVS_SPACE = "market";
static constexpr uint32_t STACK = 12 * 1024;                // TLS needs most of it, and flash needs it in internal RAM
static constexpr size_t MAX_REPLY = 16 * 1024;
static constexpr int TRIES = 4, TIMEOUT_MS = 8000;
static constexpr int STOPPED = -1;                          // By the caller
static constexpr int64_t SECOND = 1000 * 1000;

static std::mutex s_mutex;                                  // For everything down to s_running
static SignIn s_sign_in;
static std::string s_token, s_refresh;
static std::vector<std::function<void()>> s_access_changed;
static std::deque<std::function<void()>> s_jobs;
static bool s_running;
static std::atomic<int> s_revision;
static std::atomic<bool> s_stop_sign_in;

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

SignIn sign_in()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_sign_in;
}

void on_access_changed(std::function<void()> then)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_access_changed.push_back(std::move(then));
}

static void access_changed()
{
    std::vector<std::function<void()>> all;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        all = s_access_changed;
    }
    for (const auto &then : all) {
        then();
    }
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

void later(std::function<void()> job)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_jobs.push_back(std::move(job));
    if (!s_running) {
        s_running = xTaskCreatePinnedToCore(work, "github", STACK, nullptr, 3, nullptr, 0) == pdPASS;
        if (!s_running) {
            ESP_LOGE(TAG, "No memory to start");        // The job waits for the next one
        }
    }
}

// ---- Internet ----

static Reply request(const std::string &url, const std::string &token, const std::string *form, size_t max_size,
                     const Progress &progress)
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
            reply.body.reserve(announced);
            while ((got = esp_http_client_read(client, piece, sizeof(piece))) > 0 && reply.body.size() + got <= max_size) {
                reply.body.append(piece, got);
                if (progress && !progress(reply.body.size())) {
                    reply.status = STOPPED;
                    break;
                }
            }
            if (reply.status == 0 && got == 0 && esp_http_client_is_complete_data_received(client)) {
                reply.status = status;
            }
        }
    }
    esp_http_client_cleanup(client);
    return reply;
}

static Reply persistent(const std::string &url, const std::string &token, const std::string *form, size_t max_size,
                        const Progress &progress = nullptr)
{
    Reply reply;
    for (int i = 0; i < TRIES; i++) {
        reply = {};             // Firmware is big, so not two of them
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

// ---- Private repositories ----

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
        access_changed();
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
            access_changed();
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

// ---- Files ----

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

// Public ones come from where there is no limit on how many one may ask for.
Reply file(const std::string &repository, const std::string &branch, const std::string &path, size_t max_size,
           const Progress &progress)
{
    static std::map<std::string, bool> s_private;       // Only used on this task
    if (!s_private[repository]) {
        Reply reply = persistent("https://raw.githubusercontent.com/" + repository + "/" + branch + "/" + escaped(path), "", nullptr,
                                 max_size, progress);
        if (reply.status != 404 || !signed_in()) {
            return reply;
        }
    }
    const std::string url = "https://api.github.com/repos/" + repository + "/contents/" + escaped(path) + "?ref=" + branch;
    Reply reply = persistent(url, token(), nullptr, max_size, progress);
    if (reply.status == 401 && renew()) {
        reply = persistent(url, token(), nullptr, max_size, progress);
    }
    s_private[repository] = reply.status == 200;
    return reply;
}

Reply url(const std::string &folder, const std::string &path, size_t max_size, const Progress &progress)
{
    return persistent(folder + "/" + escaped(path), "", nullptr, max_size, progress);
}

void start()
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_SPACE, NVS_READONLY, &nvs) == ESP_OK) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_token = read_token(nvs, "token");
        s_refresh = read_token(nvs, "refresh");
        nvs_close(nvs);
    }
}

} // namespace github
