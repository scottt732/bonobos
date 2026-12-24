#include "ha_link.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <unistd.h>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mdns.h"

namespace ha_link {

static const char *TAG = "ha_link";
static constexpr const char *SERVICE = "_esphomelib";
static constexpr size_t MAX_CLIENTS = 3;    // Home Assistant briefly uses two while adding a device
static constexpr int64_t PING_AFTER_US = 30 * 1000000LL;
static constexpr int64_t DROP_AFTER_US = 45 * 1000000LL;
static constexpr int64_t CALL_EXPIRES_US = 1000000LL;
static constexpr int POLL_US = 30000;       // Longest an action waits for this task
static constexpr size_t CALLS_KEPT = 8;
static constexpr size_t VOICE_OUT_MAX = 300;    // Six seconds of sound

struct Client {
    int fd;
    std::unique_ptr<Session> session;
    int64_t heard;
    bool pinged;
};

struct Call {
    uint32_t id;
    Action action;
    int64_t made;
    int fd;             // Connection it was sent on, or -1 while unsent
    CallState state;
    std::string data;
};

static Identity s_identity;
static std::vector<std::string> s_entities;     // Used on the network task only
static std::vector<Sensor> s_sensors;           // As are these, once started
static const VoiceHandler *s_voice = nullptr;
static std::atomic<bool> s_enabled = false;

static std::mutex s_mutex;                  // Guards what follows
static std::vector<Snapshot> s_states;
struct Watched {
    std::string entity;
    int64_t since;
};
static std::vector<Watched> s_watched;      // For each of s_states
static std::deque<std::string> s_new_entities;  // Not yet in s_entities
static std::deque<std::pair<size_t, std::string>> s_new_values;     // Not yet in s_sensors
static std::deque<std::string> s_voice_out;
static bool s_voice_ready = false;
static int64_t s_connected_at = 0;          // 0 while Home Assistant is not connected
static std::deque<Call> s_calls;
static uint32_t s_last_id = 0;
static bool s_answered = false;
static std::string s_address;

static void on_state(size_t entity, const std::string &state)
{
    // Attributes can hold addresses with a secret in them
    if (s_entities[entity].find('#') == std::string::npos) {
        ESP_LOGI(TAG, "%s = %s", s_entities[entity].c_str(), state.c_str());
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    s_states[entity].known = true;
    s_states[entity].state = state;
}

static void on_reply(const ActionReply &reply)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    for (Call &c : s_calls) {
        if (c.id == reply.id && c.fd >= 0 && c.state == CallState::Waiting) {
            c.data = reply.data;
            c.state = reply.success ? CallState::Done : CallState::Failed;
            s_answered = true;
            ESP_LOGI(TAG, "%s %s %s (%d ms)", c.action.name.c_str(), reply.success ? "done" : "failed:",
                     reply.error.c_str(), static_cast<int>((esp_timer_get_time() - c.made) / 1000));
        }
    }
}

static void update_connected(const std::vector<Client> &clients)
{
    bool connected = false;
    bool voice = false;
    std::string from;
    for (const Client &c : clients) {
        sockaddr_in peer = {};
        socklen_t length = sizeof(peer);
        char text[INET_ADDRSTRLEN];
        if (c.session->subscribed() && s_connected_at == 0 &&
                getpeername(c.fd, reinterpret_cast<sockaddr *>(&peer), &length) == 0 &&
                inet_ntop(AF_INET, &peer.sin_addr, text, sizeof(text))) {
            from = text;
        }
        connected |= c.session->subscribed();
        voice |= c.session->takes_voice();
    }
    bool voice_lost = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        voice_lost = s_voice_ready && !voice;
        if (voice != s_voice_ready) {
            ESP_LOGI(TAG, "Assist %s", voice ? "ready" : "gone");
        }
        s_voice_ready = voice;
        if (voice_lost) {
            s_voice_out.clear();
        }
    }
    if (voice_lost && s_voice) {
        s_voice->lost();
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    if (connected == (s_connected_at != 0)) {
        return;
    }
    ESP_LOGI(TAG, "Home Assistant %s", connected ? "connected" : "disconnected");
    s_connected_at = connected ? esp_timer_get_time() : 0;
    s_address = from;
    if (!connected) {
        for (Snapshot &s : s_states) {      // Old states are not worth trusting
            s = {};
        }
    }
}

static constexpr int SLOW_MS = 300;
static constexpr int SEND_TIMEOUT_S = 10;       // Wi-Fi has bad moments of several seconds that it gets over

static bool send_all_now(int fd, const std::string &data)
{
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = send(fd, data.data() + sent, data.size() - sent, 0);
        if (n <= 0) {
            return false;
        }
        sent += n;
    }
    return true;
}

static bool send_all(int fd, const std::string &data)
{
    const int64_t started = esp_timer_get_time();
    const bool sent = send_all_now(fd, data);
    const int took = static_cast<int>((esp_timer_get_time() - started) / 1000);
    if (!sent) {
        ESP_LOGW(TAG, "Sending %u bytes failed after %d ms: errno %d", static_cast<unsigned>(data.size()), took, errno);
    } else if (took > SLOW_MS) {
        ESP_LOGW(TAG, "Sending %u bytes took %d ms", static_cast<unsigned>(data.size()), took);
    }
    return sent;
}

static void close_client(std::vector<Client> &clients, size_t i)
{
    const int fd = clients[i].fd;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (Call &c : s_calls) {
            if (c.fd == fd && c.state == CallState::Waiting) {
                c.state = CallState::Lost;
            }
        }
    }
    close(fd);
    clients.erase(clients.begin() + i);
}

static void send_calls(std::vector<Client> &clients)
{
    while (true) {
        // The newest connection, since an older one may be a dead leftover
        size_t target = clients.size();
        while (target > 0 && !clients[target - 1].session->takes_actions()) {
            target--;
        }
        std::string out;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            Call *next = nullptr;
            for (Call &c : s_calls) {
                if (c.fd < 0 && c.state == CallState::Waiting) {
                    next = &c;
                    break;
                }
            }
            if (!next) {
                return;
            }
            if (target == 0 || esp_timer_get_time() - next->made > CALL_EXPIRES_US) {
                ESP_LOGW(TAG, "%s not sent", next->action.name.c_str());
                next->state = CallState::Failed;
                continue;
            }
            next->fd = clients[target - 1].fd;
            Session::request(out, next->id, next->action);
            ESP_LOGI(TAG, "Sending %s", next->action.name.c_str());
        }
        if (!send_all(clients[target - 1].fd, out)) {
            close_client(clients, target - 1);
        }
    }
}

static void send_voice(std::vector<Client> &clients)
{
    std::string out;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const std::string &message : s_voice_out) {
            out += message;
        }
        s_voice_out.clear();
    }
    for (size_t i = clients.size(); !out.empty() && i > 0; i--) {
        if (clients[i - 1].session->takes_voice()) {
            if (!send_all(clients[i - 1].fd, out)) {
                close_client(clients, i - 1);
            }
            return;
        }
    }
}

static void add_entities(std::vector<Client> &clients)
{
    std::string out;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const std::string &entity : s_new_entities) {
            s_entities.push_back(entity);
            Session::watch(out, entity);
        }
        s_new_entities.clear();
    }
    for (size_t i = clients.size(); !out.empty() && i > 0; i--) {
        if (clients[i - 1].session->subscribed() && !send_all(clients[i - 1].fd, out)) {
            close_client(clients, i - 1);
        }
    }
}

static void send_sensors(std::vector<Client> &clients)
{
    std::string out;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const auto &[index, value] : s_new_values) {
            if (worth_sending(s_sensors[index], value)) {
                s_sensors[index].value = value;
                Session::sensor(out, index, s_sensors[index]);
            }
        }
        s_new_values.clear();
    }
    for (size_t i = clients.size(); !out.empty() && i > 0; i--) {
        if (clients[i - 1].session->takes_sensors() && !send_all(clients[i - 1].fd, out)) {
            close_client(clients, i - 1);
        }
    }
}

// False when the connection is finished
static bool service(Client &c, bool readable)
{
    const int64_t now = esp_timer_get_time();
    std::string out;
    bool open = true;
    if (readable) {
        uint8_t buffer[1460];
        const ssize_t n = recv(c.fd, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            ESP_LOGW(TAG, "Connection ended: %s %d", n == 0 ? "closed there," : "errno", n == 0 ? 0 : errno);
            return false;
        }
        c.heard = now;
        c.pinged = false;
        open = c.session->receive(buffer, n, out);
    } else if (now - c.heard > DROP_AFTER_US) {
        ESP_LOGW(TAG, "Connection went quiet");
        return false;
    } else if (now - c.heard > PING_AFTER_US && !c.pinged) {
        c.pinged = true;
        Session::ping(out);
    }
    return send_all(c.fd, out) && open;
}

static void accept_client(int listener, std::vector<Client> &clients)
{
    const int fd = accept(listener, nullptr, nullptr);
    if (fd < 0) {
        return;
    }
    if (clients.size() >= MAX_CLIENTS) {
        close_client(clients, 0);
    }
    const timeval timeout = {.tv_sec = SEND_TIMEOUT_S, .tv_usec = 0};
    const int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    clients.push_back({fd, std::make_unique<Session>(s_identity, s_entities, on_state, on_reply, s_voice), esp_timer_get_time(), false});
    clients.back().session->offer(s_sensors);
}

static int open_listener()
{
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    const int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(PORT);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || listen(fd, 2) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static esp_err_t announce()
{
    std::string mac = s_identity.mac;
    mac.erase(std::remove(mac.begin(), mac.end(), ':'), mac.end());
    std::transform(mac.begin(), mac.end(), mac.begin(), [](unsigned char c) { return std::tolower(c); });
    mdns_txt_item_t txt[] = {
        {"friendly_name", s_identity.friendly_name.c_str()},
        {"version", API_VERSION_TEXT},
        {"mac", mac.c_str()},
        {"platform", "ESP32"},
        {"board", "esp32-p4"},
        {"network", "wifi"},
    };
    return mdns_service_add(s_identity.name.c_str(), SERVICE, "_tcp", PORT, txt, sizeof(txt) / sizeof(txt[0]));
}

// Follows s_enabled. Returns the listening socket, or -1 while there is none.
static int open_or_close(int listener, std::vector<Client> &clients)
{
    if (s_enabled == (listener >= 0)) {
        return listener;
    }
    if (listener >= 0) {
        ESP_LOGI(TAG, "Turned off");
        mdns_service_remove(SERVICE, "_tcp");
        while (!clients.empty()) {
            close_client(clients, clients.size() - 1);
        }
        close(listener);
        return -1;
    }
    listener = open_listener();
    if (listener < 0) {
        ESP_LOGE(TAG, "Listening on port %u failed: errno %d", PORT, errno);
        vTaskDelay(pdMS_TO_TICKS(1000));
        return -1;
    }
    if (const esp_err_t err = announce(); err != ESP_OK) {      // It can still be added by its address
        ESP_LOGE(TAG, "Announcing on the network failed: %s", esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "Waiting for Home Assistant as %s", s_identity.name.c_str());
    return listener;
}

static void server_task(void *)
{
    int listener = -1;
    std::vector<Client> clients;
    while (true) {
        listener = open_or_close(listener, clients);
        if (listener < 0) {
            add_entities(clients);
            send_calls(clients);            // They fail, as there is nobody to send them to
            send_sensors(clients);          // Keeps the values for later
            update_connected(clients);
            vTaskDelay(pdMS_TO_TICKS(POLL_US / 1000));
            continue;
        }
        add_entities(clients);
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener, &readable);
        int highest = listener;
        for (const Client &c : clients) {
            FD_SET(c.fd, &readable);
            highest = c.fd > highest ? c.fd : highest;
        }
        timeval timeout = {.tv_sec = 0, .tv_usec = POLL_US};
        if (select(highest + 1, &readable, nullptr, nullptr, &timeout) < 0) {
            ESP_LOGE(TAG, "select failed: errno %d", errno);
            vTaskDelay(pdMS_TO_TICKS(1000));
            FD_ZERO(&readable);
        }
        for (size_t i = 0; i < clients.size();) {
            if (service(clients[i], FD_ISSET(clients[i].fd, &readable))) {
                i++;
            } else {
                close_client(clients, i);
            }
        }
        if (FD_ISSET(listener, &readable)) {
            accept_client(listener, clients);
        }
        send_calls(clients);
        send_voice(clients);
        send_sensors(clients);
        update_connected(clients);
    }
}

esp_err_t start(const std::string &friendly_name, const std::string &model)
{
    uint8_t mac[6];
    ESP_RETURN_ON_ERROR(esp_wifi_get_mac(WIFI_IF_STA, mac), TAG, "No Wi-Fi address");
    char text[24];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    s_identity.mac = text;
    snprintf(text, sizeof(text), "bonobos-%02x%02x%02x", mac[3], mac[4], mac[5]);
    s_identity.name = text;
    s_identity.friendly_name = friendly_name;
    s_identity.manufacturer = "Waveshare";
    s_identity.model = model;
    s_identity.voice = s_voice != nullptr;

    // The host name is also for computers, so it doesn't depend on Home Assistant
    ESP_RETURN_ON_ERROR(mdns_init(), TAG, "mDNS init failed");
    ESP_RETURN_ON_ERROR(mdns_hostname_set(s_identity.name.c_str()), TAG, "Host name failed");
    ESP_RETURN_ON_FALSE(xTaskCreate(server_task, "ha_link", 8192, nullptr, 5, nullptr) == pdPASS, ESP_ERR_NO_MEM, TAG,
                        "No memory for the task");
    return ESP_OK;
}

void enable(bool on)
{
    s_enabled = on;
}

bool is_enabled()
{
    return s_enabled;
}

std::string name()
{
    return s_identity.name;     // Never changes after start()
}

size_t watch(const std::string &entity)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    // An app asks again each time it starts
    for (size_t i = 0; i < s_watched.size(); i++) {
        if (s_watched[i].entity == entity) {
            return i;
        }
    }
    s_watched.push_back({entity, esp_timer_get_time()});
    s_new_entities.push_back(entity);
    s_states.emplace_back();
    return s_states.size() - 1;
}

size_t add_sensor(Sensor sensor)
{
    s_sensors.push_back(std::move(sensor));
    return s_sensors.size() - 1;
}

void publish(size_t sensor, const std::string &value)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (sensor < s_sensors.size()) {
        s_new_values.emplace_back(sensor, value);
    }
}

void set_voice_handler(const VoiceHandler *handler)
{
    s_voice = handler;
}

bool voice_ready()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_voice_ready;
}

static bool queue_voice(std::string message, bool droppable)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_voice_ready || (droppable && s_voice_out.size() >= VOICE_OUT_MAX)) {
        return false;
    }
    s_voice_out.push_back(std::move(message));
    return true;
}

bool voice_start(const std::string &conversation_id)
{
    std::string out;
    Session::voice_start(out, conversation_id);
    return queue_voice(std::move(out), false);
}

bool voice_abort()
{
    std::string out;
    Session::voice_abort(out);
    return queue_voice(std::move(out), false);
}

bool voice_audio(const int16_t *pcm, size_t samples, bool last)
{
    std::string out;
    Session::voice_audio(out, pcm, samples * sizeof(*pcm), last);
    return queue_voice(std::move(out), !last);
}

uint32_t call(Action action)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (++s_last_id == 0) {
        ++s_last_id;
    }
    if (s_calls.size() >= CALLS_KEPT) {
        s_calls.pop_front();
    }
    s_calls.push_back({s_last_id, std::move(action), esp_timer_get_time(), -1, CallState::Waiting, {}});
    return s_last_id;
}

CallState call_state(uint32_t id)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    for (const Call &c : s_calls) {
        if (c.id == id) {
            return c.state;
        }
    }
    return CallState::Lost;
}

std::string call_data(uint32_t id)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    for (const Call &c : s_calls) {
        if (c.id == id) {
            return c.data;
        }
    }
    return {};
}

std::string address()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_address;
}

std::string mac()
{
    return s_identity.mac;     // Never changes after start()
}

bool actions_answered()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_answered;
}

Snapshot get(size_t entity)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    Snapshot s = entity < s_states.size() ? s_states[entity] : Snapshot{};
    if (s_connected_at != 0) {
        s.connected = true;
        const int64_t since = std::max(s_connected_at, entity < s_watched.size() ? s_watched[entity].since : 0);
        s.connected_ms = static_cast<uint32_t>((esp_timer_get_time() - since) / 1000);
    }
    return s;
}

} // namespace ha_link
